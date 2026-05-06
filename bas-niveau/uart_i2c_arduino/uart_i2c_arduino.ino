/*
 * Drivers UART & I2C from scratch — Arduino Uno
 * ==============================================
 * Implémentation bas-niveau des protocoles UART et I2C sans
 * utilisation des bibliothèques Arduino (Wire, Serial).
 * Capteurs interfacés : DHT22 (temp/humidité), BMP180 (pression I2C),
 * MQ-135 (qualité air, ADC).
 *
 * Auteur : Vanelle Stéphanie MANGOUA
 * Matériel : Arduino Uno (ATmega328P, 16 MHz)
 */

#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>

// ── Registres UART (ATmega328P, 16 MHz, 9600 bauds) ──────────────────────────
#define BAUD      9600
#define UBRR_VAL  ((F_CPU / (16UL * BAUD)) - 1)

void uart_init(void) {
    // Vitesse de transmission
    UBRR0H = (uint8_t)(UBRR_VAL >> 8);
    UBRR0L = (uint8_t)(UBRR_VAL);
    // Activer émetteur + récepteur
    UCSR0B = (1 << TXEN0) | (1 << RXEN0);
    // Format : 8 bits de données, 1 bit de stop, pas de parité
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

void uart_send_byte(uint8_t data) {
    // Attendre que le registre d'émission soit vide
    while (!(UCSR0A & (1 << UDRE0)));
    UDR0 = data;
}

void uart_send_str(const char* str) {
    while (*str) uart_send_byte((uint8_t)(*str++));
}

void uart_send_int(int val) {
    char buf[10];
    itoa(val, buf, 10);
    uart_send_str(buf);
}

uint8_t uart_recv_byte(void) {
    while (!(UCSR0A & (1 << RXC0)));
    return UDR0;
}

// ── Registres I2C / TWI (ATmega328P) ─────────────────────────────────────────
#define F_SCL     100000UL
#define TWI_PRESC ((F_CPU / (2UL * F_SCL)) - 8)

void i2c_init(void) {
    TWSR = 0x00;                          // Prescaler = 1
    TWBR = (uint8_t)TWI_PRESC;           // Fréquence SCL ~100 kHz
    TWCR = (1 << TWEN);                   // Activer TWI
}

void i2c_start(void) {
    TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT)));
}

void i2c_stop(void) {
    TWCR = (1 << TWINT) | (1 << TWSTO) | (1 << TWEN);
    _delay_us(10);
}

void i2c_write(uint8_t data) {
    TWDR = data;
    TWCR = (1 << TWINT) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT)));
}

uint8_t i2c_read_ack(void) {
    TWCR = (1 << TWINT) | (1 << TWEN) | (1 << TWEA);
    while (!(TWCR & (1 << TWINT)));
    return TWDR;
}

uint8_t i2c_read_nack(void) {
    TWCR = (1 << TWINT) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT)));
    return TWDR;
}

// ── Lecture BMP180 (capteur pression I2C, adresse 0x77) ──────────────────────
#define BMP180_ADDR  0x77

int16_t bmp180_read_temp_raw(void) {
    // Démarrer conversion température
    i2c_start();
    i2c_write(BMP180_ADDR << 1);   // Écriture
    i2c_write(0xF4);               // Registre contrôle
    i2c_write(0x2E);               // Commande température
    i2c_stop();
    _delay_ms(5);

    // Lire résultat (registres 0xF6 / 0xF7)
    i2c_start();
    i2c_write(BMP180_ADDR << 1);
    i2c_write(0xF6);
    i2c_stop();

    i2c_start();
    i2c_write((BMP180_ADDR << 1) | 1);  // Lecture
    uint8_t msb = i2c_read_ack();
    uint8_t lsb = i2c_read_nack();
    i2c_stop();

    return (int16_t)((msb << 8) | lsb);
}

// ── Lecture MQ-135 (ADC, broche A0) ──────────────────────────────────────────
uint16_t adc_read(uint8_t canal) {
    ADMUX  = (1 << REFS0) | (canal & 0x07);   // Réf = AVcc, canal sélectionné
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);  // Prescaler /128
    ADCSRA |= (1 << ADSC);                     // Lancer conversion
    while (ADCSRA & (1 << ADSC));             // Attendre fin
    return ADC;
}

// ── Envoi JSON via UART ───────────────────────────────────────────────────────
void envoyer_json(int16_t temp_raw, uint16_t qualite_air) {
    // Conversion température simplifiée (sans compensation BMP180 complète)
    int temp_c = (temp_raw / 10) - 27;   // Approximation
    uart_send_str("{\"temp\":");
    uart_send_int(temp_c);
    uart_send_str(",\"qualite_air\":");
    uart_send_int(qualite_air);
    uart_send_str("}\r\n");
}

// ── Boucle principale ─────────────────────────────────────────────────────────
int main(void) {
    uart_init();
    i2c_init();

    uart_send_str("[INFO] Drivers UART+I2C initialisés\r\n");

    while (1) {
        int16_t temp_raw    = bmp180_read_temp_raw();
        uint16_t qualite_air = adc_read(0);   // A0 = MQ-135

        envoyer_json(temp_raw, qualite_air);

        // Alertes sur seuil qualité air
        if (qualite_air > 700) {
            uart_send_str("[ALERTE] Qualite air mauvaise !\r\n");
        }

        _delay_ms(2000);  // Acquisition toutes les 2 secondes
    }

    return 0;
}
