/*
 * ============================================================
 *  MONITORING CAPTEURS IoT — ESP32 + MQTT
 *  Surveillance environnementale temps réel
 * ============================================================
 *  Auteure  : Vanelle Stephanie MANGOUA DJOUSSEU
 *  Materiel : ESP32 DevKit + DHT22 + BMP280 + MQ-135
 *             + Ecran OLED SSD1306 0.96"
 *
 *  Librairies requises :
 *    - DHT sensor library (Adafruit)
 *    - Adafruit BMP280 Library
 *    - Adafruit SSD1306
 *    - Adafruit GFX Library
 *    - PubSubClient (MQTT)
 *    - ArduinoJson
 *
 *  SCHEMA DE CABLAGE :
 *  -------------------
 *  DHT22   : DATA -> GPIO4 (+ resistance 10k vers 3.3V)
 *  BMP280  : SDA -> GPIO21 | SCL -> GPIO22 (I2C)
 *  MQ-135  : AOUT -> GPIO34 (ADC)
 *  OLED    : SDA -> GPIO21 | SCL -> GPIO22 (I2C, meme bus)
 *  LED     : GPIO2 (LED interne ESP32)
 * ============================================================
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Wire.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_GFX.h>
#include <ArduinoJson.h>

// ─── Configuration WiFi ───────────────────────────────────
const char* SSID        = "TON_SSID";       // <- Remplacer
const char* WIFI_PASS   = "TON_MOT_DE_PASSE"; // <- Remplacer

// ─── Configuration MQTT ───────────────────────────────────
const char* MQTT_SERVER = "broker.hivemq.com"; // broker public gratuit
const int   MQTT_PORT   = 1883;
const char* MQTT_CLIENT = "ESP32_Monitoring_Stephanie";

// Topics MQTT
const char* TOPIC_TEMP    = "salle/temperature";
const char* TOPIC_HUM     = "salle/humidite";
const char* TOPIC_PRESSION= "salle/pression";
const char* TOPIC_CO2     = "salle/qualite_air";
const char* TOPIC_ALERTE  = "salle/alerte";
const char* TOPIC_JSON    = "salle/donnees";

// ─── Broches ──────────────────────────────────────────────
#define DHT_PIN        4
#define DHT_TYPE       DHT22
#define MQ135_PIN      34    // ADC1 (entrée analogique)
#define LED_PIN        2     // LED interne ESP32

// ─── OLED ─────────────────────────────────────────────────
#define OLED_WIDTH     128
#define OLED_HEIGHT    64
#define OLED_RESET     -1
#define OLED_ADDR      0x3C

// ─── Seuils d'alerte ──────────────────────────────────────
#define SEUIL_TEMP_MAX      35.0   // °C
#define SEUIL_HUM_MAX       80.0   // %
#define SEUIL_CO2_MAUVAIS   1000   // ppm (valeur ADC approx)
#define SEUIL_CO2_DANGER    2000

// ─── Intervalle de mesure ─────────────────────────────────
#define INTERVALLE_MS       5000   // 5 secondes

// ─── Objets ───────────────────────────────────────────────
DHT              dht(DHT_PIN, DHT_TYPE);
Adafruit_BMP280  bmp;
Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET);
WiFiClient       wifiClient;
PubSubClient     mqtt(wifiClient);

// ─── Variables ────────────────────────────────────────────
float    temperature  = 0;
float    humidite     = 0;
float    pression     = 0;
int      qualiteAir   = 0;
bool     alerte       = false;
String   alerteMsg    = "";
unsigned long dernierEnvoi = 0;
int      nbMesures    = 0;

// ════════════════════════════════════════════════════════════
//  CONNEXION WIFI
// ════════════════════════════════════════════════════════════
void connecterWiFi() {
  Serial.print(F("Connexion WiFi : "));
  Serial.println(SSID);
  WiFi.begin(SSID, WIFI_PASS);

  int tentatives = 0;
  while (WiFi.status() != WL_CONNECTED && tentatives < 20) {
    delay(500);
    Serial.print(".");
    tentatives++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(F("\nWiFi connecte !"));
    Serial.print(F("IP : ")); Serial.println(WiFi.localIP());
  } else {
    Serial.println(F("\nEchec WiFi - mode hors-ligne"));
  }
}

// ════════════════════════════════════════════════════════════
//  CONNEXION MQTT
// ════════════════════════════════════════════════════════════
void connecterMQTT() {
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  Serial.print(F("Connexion MQTT..."));

  int tentatives = 0;
  while (!mqtt.connected() && tentatives < 5) {
    if (mqtt.connect(MQTT_CLIENT)) {
      Serial.println(F(" connecte !"));
      mqtt.publish(TOPIC_ALERTE, "ESP32 connecte - monitoring actif");
    } else {
      Serial.print(F(" echec (rc="));
      Serial.print(mqtt.state());
      Serial.println(F(") - nouvelle tentative dans 2s"));
      delay(2000);
      tentatives++;
    }
  }
}

// ════════════════════════════════════════════════════════════
//  LECTURE CAPTEURS
// ════════════════════════════════════════════════════════════
void lireCapteurs() {
  // DHT22 : temperature et humidite
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (!isnan(t) && !isnan(h)) {
    temperature = t;
    humidite    = h;
  } else {
    Serial.println(F("[WARN] DHT22 : lecture echouee"));
  }

  // BMP280 : pression atmospherique
  pression = bmp.readPressure() / 100.0;   // Pa -> hPa

  // MQ-135 : qualite de l'air (valeur ADC brute, 0-4095 sur ESP32)
  qualiteAir = analogRead(MQ135_PIN);
}

// ════════════════════════════════════════════════════════════
//  DETECTION ALERTES
// ════════════════════════════════════════════════════════════
void verifierAlertes() {
  alerte    = false;
  alerteMsg = "";

  if (temperature > SEUIL_TEMP_MAX) {
    alerte     = true;
    alerteMsg += "TEMP ELEVEE:" + String(temperature, 1) + "C ";
  }
  if (humidite > SEUIL_HUM_MAX) {
    alerte     = true;
    alerteMsg += "HUM ELEVEE:" + String(humidite, 1) + "% ";
  }
  if (qualiteAir > SEUIL_CO2_DANGER) {
    alerte     = true;
    alerteMsg += "AIR DANGEREUX ";
  } else if (qualiteAir > SEUIL_CO2_MAUVAIS) {
    alerte     = true;
    alerteMsg += "AIR DEGRADE ";
  }

  // Clignoter LED si alerte
  digitalWrite(LED_PIN, alerte ? HIGH : LOW);
}

// ════════════════════════════════════════════════════════════
//  PUBLICATION MQTT
// ════════════════════════════════════════════════════════════
void publierMQTT() {
  if (!mqtt.connected()) {
    connecterMQTT();
  }
  mqtt.loop();

  // Publications individuelles
  mqtt.publish(TOPIC_TEMP,     String(temperature, 2).c_str());
  mqtt.publish(TOPIC_HUM,      String(humidite, 2).c_str());
  mqtt.publish(TOPIC_PRESSION, String(pression, 2).c_str());
  mqtt.publish(TOPIC_CO2,      String(qualiteAir).c_str());

  if (alerte) {
    mqtt.publish(TOPIC_ALERTE, alerteMsg.c_str());
    Serial.print(F("[ALERTE] ")); Serial.println(alerteMsg);
  }

  // Payload JSON complet
  StaticJsonDocument<256> doc;
  doc["temp"]       = temperature;
  doc["humidite"]   = humidite;
  doc["pression"]   = pression;
  doc["qualite_air"]= qualiteAir;
  doc["alerte"]     = alerte;
  doc["mesure"]     = nbMesures;

  char buffer[256];
  serializeJson(doc, buffer);
  mqtt.publish(TOPIC_JSON, buffer);

  Serial.print(F("[MQTT] ")); Serial.println(buffer);
}

// ════════════════════════════════════════════════════════════
//  AFFICHAGE OLED
// ════════════════════════════════════════════════════════════
void afficherOLED() {
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);

  // Titre
  oled.setCursor(0, 0);
  oled.println(F("-- MONITORING IoT --"));
  oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  // Donnees
  oled.setCursor(0, 14);
  oled.print(F("Temp : ")); oled.print(temperature, 1); oled.println(F(" C"));
  oled.print(F("Hum  : ")); oled.print(humidite, 1);    oled.println(F(" %"));
  oled.print(F("Press: ")); oled.print(pression, 1);    oled.println(F(" hPa"));
  oled.print(F("Air  : ")); oled.println(qualiteAir);

  // Alerte si besoin
  if (alerte) {
    oled.setCursor(0, 56);
    oled.setTextColor(SSD1306_WHITE);
    oled.print(F("!!! ALERTE !!!"));
  }

  oled.display();
}

// ════════════════════════════════════════════════════════════
//  SETUP
// ════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);

  Serial.println(F("=== MONITORING CAPTEURS IoT ==="));
  Serial.println(F("Auteure : Vanelle Stephanie MANGOUA DJOUSSEU"));

  // OLED
  if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println(F("[WARN] OLED non detecte"));
  } else {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(10, 20);
    oled.println(F("MONITORING IoT"));
    oled.setCursor(10, 35);
    oled.println(F("Initialisation..."));
    oled.display();
  }

  // DHT22
  dht.begin();

  // BMP280
  if (!bmp.begin(0x76)) {
    Serial.println(F("[WARN] BMP280 non detecte - verifier cablage I2C"));
  }
  bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                   Adafruit_BMP280::SAMPLING_X2,
                   Adafruit_BMP280::SAMPLING_X16,
                   Adafruit_BMP280::FILTER_X16,
                   Adafruit_BMP280::STANDBY_MS_500);

  // WiFi + MQTT
  connecterWiFi();
  if (WiFi.status() == WL_CONNECTED) {
    connecterMQTT();
  }

  Serial.println(F("Demarrage monitoring dans 3s..."));
  delay(3000);
}

// ════════════════════════════════════════════════════════════
//  LOOP
// ════════════════════════════════════════════════════════════
void loop() {
  unsigned long maintenant = millis();

  if (maintenant - dernierEnvoi >= INTERVALLE_MS) {
    dernierEnvoi = maintenant;
    nbMesures++;

    lireCapteurs();
    verifierAlertes();
    afficherOLED();
    publierMQTT();

    // Serial debug
    Serial.print(F("[#")); Serial.print(nbMesures); Serial.print(F("] "));
    Serial.print(F("T=")); Serial.print(temperature, 1); Serial.print(F("C "));
    Serial.print(F("H=")); Serial.print(humidite, 1);    Serial.print(F("% "));
    Serial.print(F("P=")); Serial.print(pression, 1);    Serial.print(F("hPa "));
    Serial.print(F("AQ=")); Serial.println(qualiteAir);
  }

  mqtt.loop();   // Maintenir connexion MQTT
}
