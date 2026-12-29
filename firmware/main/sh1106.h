/*
 * sh1106.h - Driver mínimo para la OLED SH1106 de 128x64 por SPI.
 *
 * Funciona con un "framebuffer": dibujamos en un array de 1024 bytes en RAM
 * y luego sh1106_flush() lo envía entero a la pantalla.
 *
 * Organización del framebuffer (igual que la del controlador):
 *   8 "páginas" de 8 filas cada una. El byte fb[page*128 + x] contiene
 *   los 8 píxeles verticales de la columna x en esa página (bit0 = fila de arriba).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#define SH1106_WIDTH   128
#define SH1106_HEIGHT  64

esp_err_t sh1106_init(void);

/* Envía el framebuffer completo a la pantalla. */
void sh1106_flush(const uint8_t *fb);

/* Brillo / contraste: 0..255 */
void sh1106_set_contrast(uint8_t value);

/* Gira la imagen 180º (por si la pantalla se monta al revés). */
void sh1106_set_flip(bool flipped);

/* Apaga o enciende el panel (el contenido de la RAM se conserva). */
void sh1106_set_power(bool on);
