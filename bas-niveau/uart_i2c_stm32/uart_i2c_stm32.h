/*
 * uart_i2c_stm32.h — Interface drivers UART2 & I2C1 bare-metal STM32
 */
#ifndef UART_I2C_STM32_H
#define UART_I2C_STM32_H

#include <stdint.h>
#include "stm32f1xx.h"   // Remplacer par stm32l0xx.h pour STM32L053

// ── UART2 ─────────────────────────────────────────────────────────────────────
void    uart2_init(void);
void    uart2_send_byte(uint8_t c);
void    uart2_send_str(const char* s);
void    uart2_send_int(int val);
uint8_t uart2_recv_byte(void);

// ── I2C1 ──────────────────────────────────────────────────────────────────────
void    i2c1_init(void);
void    i2c1_start(void);
void    i2c1_stop(void);
void    i2c1_send_addr(uint8_t addr, uint8_t rw);
void    i2c1_write_byte(uint8_t data);
uint8_t i2c1_read_byte(uint8_t ack);

// ── DHT22 ─────────────────────────────────────────────────────────────────────
void dht22_init(void);
int  dht22_read(int16_t* temperature, uint16_t* humidite);
// Retourne 0=OK, -1=pas de réponse, -2=checksum invalide
// temperature : valeur × 10 (ex: 235 = 23.5 °C)
// humidite    : valeur × 10 (ex: 650 = 65.0 %)

#endif /* UART_I2C_STM32_H */
