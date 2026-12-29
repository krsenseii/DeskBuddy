/*
 * board.h - Conexiones físicas de Desk Buddy (ESP32-C3 Super Mini)
 *
 * Si cambias algún cable, solo tienes que tocar este archivo.
 * IMPORTANTE: comprueba el pinout de tu placa concreta antes de soldar.
 */
#pragma once

#include "driver/gpio.h"

/* ---------- Pantalla OLED SH1106 (SPI) ---------- */
#define PIN_OLED_SCLK   GPIO_NUM_4   /* CLK / SCK  */
#define PIN_OLED_MOSI   GPIO_NUM_6   /* MOSI / DIN */
#define PIN_OLED_CS     GPIO_NUM_7   /* CS         */
#define PIN_OLED_DC     GPIO_NUM_3   /* DC / A0    */
#define PIN_OLED_RST    GPIO_NUM_1   /* RES / RST  */

/* El SH1106 admite ~4 MHz según datasheet; muchos módulos aguantan más. */
#define OLED_SPI_HZ     (1 * 1000 * 1000)  /* 1 MHz: seguro con cables dupont; con soldadura puede subirse a 4 MHz */

/* Prueba de pantalla al arrancar: la enciende entera en blanco 2 s.
 * Si no se ve nada, la pantalla no recibe los comandos (cableado, alimentación o
 * módulo en modo I2C). Poner a 0 cuando todo funcione. */
#define OLED_SELFTEST   0

/* Prueba de cableado: antes de usar la pantalla pone cada pin en alto (3,3 V)
 * durante 4 s, uno tras otro (2 vueltas), y lo dice por el monitor serie.
 * Mide con el multímetro en la patilla de la PANTALLA, no en la placa. Poner a 0 al acabar. */
#define OLED_PINTEST    0

/* ---------- Sensor táctil TTP223 ---------- */
#define PIN_TOUCH       GPIO_NUM_10  /* OUT: nivel alto mientras se toca (modo por defecto) */

/* ---------- Versión ---------- */
#define DESKBUDDY_FW_VERSION "1.0.0"
