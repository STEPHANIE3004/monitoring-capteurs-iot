# 🌡️ Monitoring Capteurs IoT — ESP32 + MQTT

Système de surveillance environnementale temps réel basé sur ESP32. Mesure température, humidité, pression et qualité de l'air — publie sur un broker MQTT et affiche sur écran OLED.

## 📸 Aperçu — Serial Monitor ESP32

![Serial Monitor ESP32](docs/screenshot_iot.png)

## 🎯 Fonctionnalités

- Lecture **DHT22** (température + humidité) toutes les 5 secondes
- Lecture **BMP280** via I2C (pression atmosphérique)
- Lecture **MQ-135** via ADC (qualité de l'air / CO2)
- Publication **MQTT** sur 5 topics distincts + payload **JSON complet**
- Affichage temps réel sur **écran OLED SSD1306 0,96"**
- **Alertes automatiques** (température, humidité, qualité air)
- LED clignotante en cas d'alerte

## 🔧 Matériel

| Composant | Référence | Protocole |
|-----------|-----------|-----------|
| Microcontrôleur | ESP32 DevKit v1 | — |
| Température + Humidité | DHT22 (AM2302) | 1-Wire |
| Pression | BMP280 | I2C (0x76) |
| Qualité air | MQ-135 | Analogique ADC |
| Affichage | OLED SSD1306 0,96" | I2C (0x3C) |
| LED alerte | LED rouge 5 mm | GPIO2 |
| Broker MQTT | HiveMQ public | WiFi/TCP |

## 📌 Schéma de câblage

```
ESP32 DevKit
├── GPIO4  → DHT22 DATA  (+ résistance pull-up 10 kΩ vers 3,3V)
├── GPIO21 → SDA  (BMP280 + OLED — bus I2C partagé)
├── GPIO22 → SCL  (BMP280 + OLED — bus I2C partagé)
├── GPIO34 → MQ-135 AOUT (ADC1)
└── GPIO2  → LED interne (alerte)

Alimentation : 3,3V → DHT22, BMP280, OLED
               5V   → MQ-135 (via VIN ESP32)
```

## 📡 Topics MQTT

| Topic | Contenu | Exemple |
|-------|---------|---------|
| `salle/temperature` | float °C | `23.40` |
| `salle/humidite` | float % | `58.20` |
| `salle/pression` | float hPa | `1013.25` |
| `salle/qualite_air` | int ADC | `380` |
| `salle/alerte` | string | `TEMP ELEVEE:36.2C` |
| `salle/donnees` | JSON complet | `{"temp":23.4,...}` |

## 📚 Librairies requises

```
DHT sensor library       — Adafruit
Adafruit BMP280 Library  — Adafruit
Adafruit SSD1306         — Adafruit
Adafruit GFX Library     — Adafruit
PubSubClient             — Nick O'Leary
ArduinoJson              — Benoit Blanchon
```

## ⚙️ Configuration

Modifier dans le code avant de téléverser :
```cpp
const char* SSID      = "TON_SSID";
const char* WIFI_PASS = "TON_MOT_DE_PASSE";
```

## 🔺 Seuils d'alerte

| Paramètre | Seuil déclenchement |
|-----------|---------------------|
| Température | > 35 °C |
| Humidité | > 80 % |
| Qualité air (ADC) | > 1000 → dégradé · > 2000 → dangereux |

## 🛠️ Technologies

**C++ Arduino / ESP32** · **WiFi** · **MQTT** · **I2C** · **ADC** · **JSON**

## 👩‍💻 Auteure

**Vanelle Stéphanie MANGOUA DJOUSSEU** — Recherche d'alternance en IA & Systèmes Embarqués
