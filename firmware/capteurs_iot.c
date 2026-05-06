/*
 * capteurs_iot.c - Firmware monitoring capteurs IoT (temperature, humidite, CO2, pression)
 * Cible : ESP32 / Arduino (simulation sur PC)
 * Auteure : Vanelle Stephanie MANGOUA DJOUSSEU
 *
 * Protocoles simules : I2C (BME280), UART, MQTT (via print)
 * Capteurs : DHT22 (temp/hum), MQ-135 (CO2), BMP280 (pression)
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include <math.h>
#include <string.h>

/* ─── Configuration ─────────────────────────────────────────────────── */
#define SEUIL_TEMP_MAX     35.0f   /* Celsius */
#define SEUIL_HUM_MAX      80.0f   /* % */
#define SEUIL_CO2_MAX      1000.0f /* ppm */
#define SEUIL_PRESSION_MIN 950.0f  /* hPa */
#define INTERVALLE_MS      2000
#define NB_MESURES_MOY     5

/* ─── MQTT topics ─────────────────────────────────────────────────────── */
#define MQTT_TOPIC_TEMP    "iot/salle/temperature"
#define MQTT_TOPIC_HUM     "iot/salle/humidite"
#define MQTT_TOPIC_CO2     "iot/salle/co2"
#define MQTT_TOPIC_PRES    "iot/salle/pression"
#define MQTT_TOPIC_ALERTE  "iot/salle/alerte"

/* ─── Types ─────────────────────────────────────────────────────────── */
typedef struct {
    float    temperature;   /* Celsius */
    float    humidite;      /* % relatif */
    float    co2;           /* ppm */
    float    pression;      /* hPa */
    uint32_t timestamp;     /* epoch */
    bool     alerte;
    char     alerte_msg[128];
} MesureCapteur;

typedef struct {
    MesureCapteur historique[100];
    int           nb_mesures;
    float         moy_temp;
    float         moy_hum;
    float         moy_co2;
    uint32_t      nb_alertes;
} SystemeMonitoring;

/* ─── Simulation capteurs ────────────────────────────────────────────── */
static float bruit_gaussien(float mean, float std) {
    /* Box-Muller */
    float u1 = (float)(rand() + 1) / ((float)RAND_MAX + 1);
    float u2 = (float)(rand() + 1) / ((float)RAND_MAX + 1);
    float z  = sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159f * u2);
    return mean + std * z;
}

static float lire_temperature(void) {
    return bruit_gaussien(23.0f, 3.0f);
}

static float lire_humidite(void) {
    float h = bruit_gaussien(55.0f, 12.0f);
    if (h < 0.0f) h = 0.0f;
    if (h > 100.0f) h = 100.0f;
    return h;
}

static float lire_co2(void) {
    return bruit_gaussien(450.0f, 150.0f);
}

static float lire_pression(void) {
    return bruit_gaussien(1013.25f, 10.0f);
}

/* ─── MQTT publish simule ─────────────────────────────────────────────── */
static void mqtt_publish(const char *topic, float valeur, const char *unite) {
    printf("  [MQTT] %s : %.2f %s\n", topic, valeur, unite);
}

/* ─── Detection alertes ──────────────────────────────────────────────── */
static void verifier_alertes(MesureCapteur *m) {
    m->alerte = false;
    m->alerte_msg[0] = '\0';

    if (m->temperature > SEUIL_TEMP_MAX) {
        m->alerte = true;
        snprintf(m->alerte_msg, sizeof(m->alerte_msg),
                 "ALERTE TEMP: %.1f C > %.1f C", m->temperature, SEUIL_TEMP_MAX);
    }
    if (m->humidite > SEUIL_HUM_MAX) {
        m->alerte = true;
        snprintf(m->alerte_msg + strlen(m->alerte_msg),
                 sizeof(m->alerte_msg) - strlen(m->alerte_msg),
                 " | ALERTE HUM: %.1f %%", m->humidite);
    }
    if (m->co2 > SEUIL_CO2_MAX) {
        m->alerte = true;
        snprintf(m->alerte_msg + strlen(m->alerte_msg),
                 sizeof(m->alerte_msg) - strlen(m->alerte_msg),
                 " | ALERTE CO2: %.0f ppm", m->co2);
    }
    if (m->pression < SEUIL_PRESSION_MIN) {
        m->alerte = true;
        snprintf(m->alerte_msg + strlen(m->alerte_msg),
                 sizeof(m->alerte_msg) - strlen(m->alerte_msg),
                 " | ALERTE PRESSION: %.1f hPa", m->pression);
    }
}

/* ─── Lire et publier une mesure ─────────────────────────────────────── */
static void effectuer_mesure(SystemeMonitoring *sys) {
    MesureCapteur m;
    m.temperature = lire_temperature();
    m.humidite    = lire_humidite();
    m.co2         = lire_co2();
    m.pression    = lire_pression();
    m.timestamp   = (uint32_t)time(NULL);

    verifier_alertes(&m);

    /* Publication MQTT */
    printf("\n[MESURE #%d] ts=%u\n", sys->nb_mesures + 1, m.timestamp);
    mqtt_publish(MQTT_TOPIC_TEMP, m.temperature, "C");
    mqtt_publish(MQTT_TOPIC_HUM,  m.humidite,    "%");
    mqtt_publish(MQTT_TOPIC_CO2,  m.co2,         "ppm");
    mqtt_publish(MQTT_TOPIC_PRES, m.pression,    "hPa");

    if (m.alerte) {
        sys->nb_alertes++;
        printf("  *** %s ***\n", m.alerte_msg);
        mqtt_publish(MQTT_TOPIC_ALERTE, 1.0f, "");
    }

    /* Stocker dans historique */
    if (sys->nb_mesures < 100) {
        sys->historique[sys->nb_mesures] = m;
    }
    sys->nb_mesures++;

    /* Mise a jour moyennes glissantes */
    int n = sys->nb_mesures;
    sys->moy_temp = sys->moy_temp + (m.temperature - sys->moy_temp) / n;
    sys->moy_hum  = sys->moy_hum  + (m.humidite    - sys->moy_hum)  / n;
    sys->moy_co2  = sys->moy_co2  + (m.co2         - sys->moy_co2)  / n;
}

/* ─── Rapport final ──────────────────────────────────────────────────── */
static void afficher_rapport(const SystemeMonitoring *sys) {
    printf("\n╔════════════════════════════════════╗\n");
    printf("║   RAPPORT MONITORING IoT           ║\n");
    printf("╠════════════════════════════════════╣\n");
    printf("║  Mesures effectuees : %-13d ║\n", sys->nb_mesures);
    printf("║  Alertes detectees  : %-13u ║\n", sys->nb_alertes);
    printf("║  Temp. moyenne      : %-10.2f C   ║\n", sys->moy_temp);
    printf("║  Hum. moyenne       : %-10.2f %%   ║\n", sys->moy_hum);
    printf("║  CO2 moyen          : %-10.2f ppm ║\n", sys->moy_co2);
    printf("╚════════════════════════════════════╝\n");
}

/* ─── Main ──────────────────────────────────────────────────────────── */
int main(void) {
    srand((unsigned)time(NULL));
    SystemeMonitoring sys = {0};

    printf("╔════════════════════════════════════╗\n");
    printf("║   MONITORING CAPTEURS IoT - ESP32  ║\n");
    printf("╚════════════════════════════════════╝\n");
    printf("Seuils : T<%.0fC | H<%.0f%% | CO2<%.0fppm\n\n",
           SEUIL_TEMP_MAX, SEUIL_HUM_MAX, SEUIL_CO2_MAX);

    /* Simulation de 15 cycles de mesure */
    for (int i = 0; i < 15; i++) {
        effectuer_mesure(&sys);
    }

    afficher_rapport(&sys);
    return 0;
}
