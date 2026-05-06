/*
 * Drivers UART & I2C from scratch — STM32 (bare-metal, sans HAL)
 * ===============================================================
 * Implémentation directe des registres STM32F103 (Nucleo-F103RB)
 * pour communication UART2 (PA2/PA3) et I2C1 (PB6/PB7).
 *
 * Auteur : Vanelle Stéphanie MANGOUA
 * Cible  : STM32F103RBT6 @ 72 MHz (ou STM32L053 avec adaptations mineures)
 */

#include "uart_i2c_stm32.h"
#include <stdint.h>

// ════════════════════════════════════════════════════════════════════════════
//  UART2 — PA2 (TX) / PA3 (RX)  @ 9600 bauds
// ════════════════════════════════════════════════════════════════════════════

void uart2_init(void) {
    // 1. Activer horloges GPIOA + USART2
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    // 2. PA2 en mode AF push-pull (TX), PA3 en entrée flottante (RX)
    GPIOA->CRL &= ~(0xFF << 8);
    GPIOA->CRL |=  (0xAB << 8);   // PA2: AF_PP 50MHz | PA3: IN_FLOAT

    // 3. Baudrate : PCLK1 = 36 MHz → BRR = 36000000/9600 = 3750
    USART2->BRR = 3750;

    // 4. Activer USART, émetteur et récepteur
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

void uart2_send_byte(uint8_t c) {
    while (!(USART2->SR & USART_SR_TXE));
    USART2->DR = c;
}

void uart2_send_str(const char* s) {
    while (*s) uart2_send_byte((uint8_t)(*s++));
}

void uart2_send_int(int val) {
    if (val < 0) { uart2_send_byte('-'); val = -val; }
    if (val >= 10) uart2_send_int(val / 10);
    uart2_send_byte('0' + (val % 10));
}

uint8_t uart2_recv_byte(void) {
    while (!(USART2->SR & USART_SR_RXNE));
    return (uint8_t)USART2->DR;
}

// ════════════════════════════════════════════════════════════════════════════
//  I2C1 — PB6 (SCL) / PB7 (SDA)  @ 100 kHz
// ════════════════════════════════════════════════════════════════════════════

void i2c1_init(void) {
    // 1. Activer horloges GPIOB + I2C1
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;

    // 2. PB6 & PB7 en AF open-drain
    GPIOB->CRL &= ~(0xFF << 24);
    GPIOB->CRL |=  (0xFF << 24);   // AF_OD 50MHz pour PB6 et PB7

    // 3. Reset + configuration I2C
    I2C1->CR1 = I2C_CR1_SWRST;
    I2C1->CR1 = 0;

    // FREQ = 36 MHz (PCLK1), CCR pour 100 kHz, TRISE
    I2C1->CR2   = 36;                 // Fréquence périphérique en MHz
    I2C1->CCR   = 180;               // 36 MHz / (2 × 100 kHz) = 180
    I2C1->TRISE = 37;                // (36 MHz × 1µs) + 1

    // 4. Activer I2C
    I2C1->CR1 |= I2C_CR1_PE;
}

static void i2c1_wait_flag(uint32_t flag, volatile uint32_t* reg) {
    while (!(*reg & flag));
}

void i2c1_start(void) {
    I2C1->CR1 |= I2C_CR1_START;
    i2c1_wait_flag(I2C_SR1_SB, &I2C1->SR1);
}

void i2c1_stop(void) {
    I2C1->CR1 |= I2C_CR1_STOP;
}

void i2c1_send_addr(uint8_t addr, uint8_t rw) {
    I2C1->DR = (addr << 1) | rw;
    i2c1_wait_flag(I2C_SR1_ADDR, &I2C1->SR1);
    (void)I2C1->SR2;   // Lecture SR2 pour effacer ADDR
}

void i2c1_write_byte(uint8_t data) {
    i2c1_wait_flag(I2C_SR1_TXE, &I2C1->SR1);
    I2C1->DR = data;
    i2c1_wait_flag(I2C_SR1_BTF, &I2C1->SR1);
}

uint8_t i2c1_read_byte(uint8_t ack) {
    if (ack) {
        I2C1->CR1 |= I2C_CR1_ACK;
    } else {
        I2C1->CR1 &= ~I2C_CR1_ACK;
        i2c1_stop();
    }
    i2c1_wait_flag(I2C_SR1_RXNE, &I2C1->SR1);
    return (uint8_t)I2C1->DR;
}

// ════════════════════════════════════════════════════════════════════════════
//  Lecture DHT22 via GPIO (protocole one-wire simplifié)
// ════════════════════════════════════════════════════════════════════════════

#define DHT22_PIN    0    // PA0

static void delay_us(uint32_t us) {
    // Approximation à 72 MHz : 72 cycles/µs
    volatile uint32_t n = us * 72;
    while (n--);
}

void dht22_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;
}

int dht22_read(int16_t* temperature, uint16_t* humidite) {
    uint8_t data[5] = {0};

    // Signal start : PA0 en sortie, LOW 18ms, puis HIGH 40µs
    GPIOA->CRL = (GPIOA->CRL & ~(0xF)) | 0x3;   // PP 50MHz
    GPIOA->BSRR = (1 << (DHT22_PIN + 16));       // LOW
    delay_us(18000);
    GPIOA->BSRR = (1 << DHT22_PIN);              // HIGH
    delay_us(40);

    // Basculer en entrée
    GPIOA->CRL = (GPIOA->CRL & ~(0xF)) | 0x4;   // IN FLOAT

    // Attendre réponse du capteur
    delay_us(80);
    if (!(GPIOA->IDR & (1 << DHT22_PIN))) return -1;
    delay_us(80);

    // Lire 40 bits
    for (int i = 0; i < 40; i++) {
        while (!(GPIOA->IDR & (1 << DHT22_PIN)));
        delay_us(30);
        if (GPIOA->IDR & (1 << DHT22_PIN)) {
            data[i / 8] |= (1 << (7 - (i % 8)));
        }
        while (GPIOA->IDR & (1 << DHT22_PIN));
    }

    // Vérification checksum
    if (data[4] != ((data[0] + data[1] + data[2] + data[3]) & 0xFF))
        return -2;

    *humidite    = ((uint16_t)data[0] << 8) | data[1];
    *temperature = ((int16_t)(data[2] & 0x7F) << 8) | data[3];
    if (data[2] & 0x80) *temperature = -*temperature;

    return 0;
}

// ════════════════════════════════════════════════════════════════════════════
//  Boucle principale
// ════════════════════════════════════════════════════════════════════════════

int main(void) {
    uart2_init();
    i2c1_init();
    dht22_init();

    uart2_send_str("[STM32] Drivers UART2 + I2C1 + DHT22 initialisés\r\n");

    int16_t  temp  = 0;
    uint16_t humid = 0;

    while (1) {
        int ret = dht22_read(&temp, &humid);

        if (ret == 0) {
            uart2_send_str("{\"temp\":");
            uart2_send_int(temp / 10);
            uart2_send_byte('.');
            uart2_send_int(temp % 10);
            uart2_send_str(",\"humidite\":");
            uart2_send_int(humid / 10);
            uart2_send_str("}\r\n");
        } else {
            uart2_send_str("[ERR] Lecture DHT22 échouée\r\n");
        }

        // Délai ~2s (approximation)
        for (volatile uint32_t i = 0; i < 2000000; i++);
    }

    return 0;
}
