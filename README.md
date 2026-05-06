# 🌡️ Monitoring Capteurs IoT — Pile complète : ESP32/MQTT + Drivers bare-metal

Système de surveillance environnementale temps réel qui couvre **deux niveaux de la pile embarquée** :  
un module haut niveau (ESP32 + WiFi + MQTT) et des drivers bas-niveau écrits **from scratch** sur ATmega328P et STM32 — sans bibliothèques d'abstraction.

![Arduino](https://img.shields.io/badge/Arduino-ESP32%20%7C%20ATmega328P-teal?logo=arduino)
![STM32](https://img.shields.io/badge/STM32-F103%20bare--metal-blue)
![MQTT](https://img.shields.io/badge/MQTT-HiveMQ-purple)
![Python](https://img.shields.io/badge/Python-visualisation%20série-blue?logo=python)

---

## 🎯 Pourquoi ce projet est à deux niveaux

La plupart des projets IoT s'arrêtent à `Wire.begin()` et `Serial.println()`.  
Ce projet montre ce qui se passe **en dessous** : implémentation directe des registres UART et I2C, gestion des drapeaux matériels, initialisation des horloges GPIO — d'abord sur ATmega328P, puis portage sur STM32F103.

```
Niveau haut   →  ESP32 + bibliothèques Arduino + WiFi + MQTT + OLED
                        ↕  (mêmes capteurs, même logique)
Niveau bas    →  ATmega328P / STM32 + registres directs (UART, I2C, ADC, GPIO)
                        ↕
Visualisation →  Python : lecture port série + graphiques temps réel + alertes
```

---

## 🏗️ Architecture complète

```
monitoring-capteurs-iot/
├── monitoring_iot/
│   └── monitoring_iot.ino          ← ESP32 : WiFi + MQTT + DHT22 + BMP280 + OLED
│
├── bas-niveau/
│   ├── uart_i2c_arduino/
│   │   └── uart_i2c_arduino.ino    ← ATmega328P : UART/I2C from scratch (registres AVR)
│   ├── uart_i2c_stm32/
│   │   ├── uart_i2c_stm32.c        ← STM32F103 : UART2/I2C1 bare-metal (sans HAL)
│   │   └── uart_i2c_stm32.h        ← Interface drivers + DHT22 one-wire
│   └── visualisation_python/
│       └── monitor_serie.py        ← PC : lecture JSON série + graphiques animés
│
├── firmware/
│   └── capteurs_iot.c              ← Firmware C portable (simulation PC)
└── docs/
    └── screenshot_iot.png
```

---

## 📡 Module 1 — ESP32 haut niveau (WiFi + MQTT)

**Cible :** ESP32 DevKit v1 · **Fichier :** `monitoring_iot/monitoring_iot.ino`

Utilise les bibliothèques Arduino pour se concentrer sur la logique applicative : acquisition multi-capteurs toutes les 5 secondes, publication MQTT structurée, affichage OLED et gestion des alertes.

### Capteurs interfacés

| Capteur | Mesure | Interface |
|---------|--------|-----------|
| DHT22 (AM2302) | Température + Humidité | 1-Wire |
| BMP280 | Pression atmosphérique | I2C (0x76) |
| MQ-135 | Qualité de l'air / CO2 | ADC analogique |
| SSD1306 OLED | Affichage local | I2C (0x3C) |

### Câblage ESP32

```
ESP32 DevKit
├── GPIO4  → DHT22 DATA  (+ résistance pull-up 10 kΩ vers 3,3V)
├── GPIO21 → SDA  (BMP280 + OLED — bus I2C partagé)
├── GPIO22 → SCL  (BMP280 + OLED — bus I2C partagé)
├── GPIO34 → MQ-135 AOUT (ADC1 — entrée seule)
└── GPIO2  → LED interne (alerte)
```

### Topics MQTT publiés

| Topic | Contenu | Exemple |
|-------|---------|---------|
| `salle/temperature` | float °C | `23.40` |
| `salle/humidite` | float % | `58.20` |
| `salle/pression` | float hPa | `1013.25` |
| `salle/qualite_air` | int ADC | `380` |
| `salle/alerte` | string | `TEMP ELEVEE:36.2C` |
| `salle/donnees` | JSON complet | `{"temp":23.4,"hum":58.2,...}` |

### Seuils d'alerte

| Paramètre | Seuil |
|-----------|-------|
| Température | > 35 °C |
| Humidité | > 80 % |
| Qualité air | ADC > 1000 → dégradé · > 2000 → dangereux |

---

## ⚙️ Module 2 — Drivers UART/I2C from scratch

C'est la valeur ajoutée principale : implémenter UART et I2C **sans Wire, sans Serial** — directement dans les registres matériels.

### 2a — ATmega328P (Arduino Uno)

**Fichier :** `bas-niveau/uart_i2c_arduino/uart_i2c_arduino.ino`  
**Registres :** `UBRR0H/L`, `UCSR0B/C`, `TWBR`, `TWCR`, `TWSR`, `ADMUX`, `ADCSRA`

```c
// UART 9600 bauds — calcul UBRR et config registres directs
#define UBRR_VAL  ((F_CPU / (16UL * BAUD)) - 1)

void uart_init(void) {
    UBRR0H = (uint8_t)(UBRR_VAL >> 8);
    UBRR0L = (uint8_t)(UBRR_VAL);
    UCSR0B = (1 << TXEN0) | (1 << RXEN0);   // Activer TX + RX
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00); // 8 bits, 1 stop, no parity
}

// I2C 100 kHz — module TWI ATmega328P
void i2c_init(void) {
    TWSR = 0x00;               // Prescaler = 1
    TWBR = (uint8_t)TWI_PRESC; // F_CPU/(2×F_SCL) - 8
    TWCR = (1 << TWEN);        // Activer TWI
}
```

Fonctions implémentées : `uart_init/send_byte/send_str/recv_byte`, `i2c_init/start/stop/write/read_ack/read_nack`, `adc_read` (ADC 10 bits), lecture BMP180 via I2C, envoi JSON sans printf.

### 2b — STM32F103 (Nucleo-F103RB) — bare-metal sans HAL

**Fichiers :** `bas-niveau/uart_i2c_stm32/`  
**Registres :** `RCC->APB1/2ENR`, `GPIOA/B->CRL`, `USART2->BRR/CR1`, `I2C1->CCR/TRISE/CR2`

```c
// UART2 — horloges, GPIO AF, baudrate
void uart2_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;    // Horloge GPIOA
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;  // Horloge USART2
    GPIOA->CRL   &= ~(0xFF << 8);
    GPIOA->CRL   |=  (0xAB << 8);  // PA2: AF_PP 50MHz | PA3: IN_FLOAT
    USART2->BRR   = 3750;           // PCLK1=36MHz / 9600 bauds
    USART2->CR1   = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

// I2C1 — CCR et TRISE pour 100 kHz sur PCLK1=36 MHz
void i2c1_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    I2C1->CR2    = 36;    // Fréquence périphérique MHz
    I2C1->CCR    = 180;   // 36MHz / (2 × 100kHz)
    I2C1->TRISE  = 37;    // (36MHz × 1µs) + 1
    I2C1->CR1   |= I2C_CR1_PE;
}
```

Bonus : lecture DHT22 one-wire implémentée bit à bit via GPIO (`dht22_read`) avec vérification du checksum 8 bits.

---

## 🐍 Module 3 — Visualisation Python temps réel

**Fichier :** `bas-niveau/visualisation_python/monitor_serie.py`

Reçoit les trames JSON du microcontrôleur via UART et affiche 3 graphiques animés avec détection d'alertes.

```bash
# Connecté à Arduino/STM32
python monitor_serie.py --port COM3 --baud 9600

# Mode démo (sans matériel — données simulées)
python monitor_serie.py --port DEMO
```

Architecture : thread de lecture série dédié (non-bloquant), buffers circulaires 60 mesures, animation matplotlib toutes les 2 secondes, alertes loggées avec horodatage.

---

## ⚠️ Limites connues

**Broker MQTT public.** HiveMQ public est utilisé pour la démo — en production, un broker privé avec TLS (Mosquitto, AWS IoT) est requis.

**Drivers sans timeout.** Les boucles `while(flag)` dans les drivers ATmega/STM32 n'ont pas de timeout — un bus bloqué provoquerait un gel. En production : watchdog hardware obligatoire.

**DHT22 one-wire sur STM32 approximatif.** Les délais sont estimés par boucles de comptage, non calibrés sur timer hardware. Acceptable pour un prototype, à remplacer par TIM pour garantir le timing.

**MQ-135 en valeur ADC brute.** La conversion en ppm CO2 nécessite la courbe Rs/Ro de la datasheet et une mesure de calibration en air pur — non implémentée pour rester lisible.

---

## ⚙️ Installation & Lancement

### ESP32 (haut niveau)
```
Arduino IDE → Boards Manager → ESP32 by Espressif
Bibliothèques : DHT sensor library, Adafruit BMP280, Adafruit SSD1306,
                PubSubClient (Nick O'Leary), ArduinoJson
Modifier SSID/WIFI_PASS → Téléverser
```

### Drivers ATmega328P
```
Arduino IDE → Arduino Uno
Aucune bibliothèque externe — avr/io.h + util/delay.h uniquement
```

### Drivers STM32
```
STM32CubeIDE ou arm-none-eabi-gcc
Cible : STM32F103RBT6 — CMSIS uniquement (stm32f1xx.h), pas de HAL
```

### Visualisation Python
```bash
pip install pyserial matplotlib
python bas-niveau/visualisation_python/monitor_serie.py --port COM3
```

---

## 🛠️ Technologies

**ESP32 (Xtensa LX6)** · **ATmega328P (AVR 8 bits)** · **STM32F103 (ARM Cortex-M3)** · **MQTT** · **WiFi** · **I2C** · **UART** · **ADC one-wire** · **Python / matplotlib / pyserial**

---

## 👩‍💻 Auteure

**Vanelle Stéphanie MANGOUA** — Recherche d'alternance en IA & Systèmes Embarqués
