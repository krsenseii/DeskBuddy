/*
 * gfx.h - Primitivas de dibujo sobre el framebuffer de 128x64 (1 bit por píxel).
 *
 * Este módulo NO depende de ESP-IDF: se puede compilar en el PC
 * (ver firmware/sim) para previsualizar pantallas como imágenes.
 *
 * Colores: 0 = apagado (negro), 1 = encendido, 2 = invertir.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#define GFX_W 128
#define GFX_H 64

enum { GFX_BLACK = 0, GFX_WHITE = 1, GFX_INVERT = 2 };

typedef enum {
    GFX_ALIGN_LEFT,
    GFX_ALIGN_CENTER,
    GFX_ALIGN_RIGHT,
} gfx_align_t;

uint8_t *gfx_buffer(void);
void gfx_clear(void);

void gfx_pixel(int x, int y, int c);
bool gfx_get_pixel(int x, int y);
void gfx_hline(int x, int y, int w, int c);
void gfx_vline(int x, int y, int h, int c);
void gfx_line(int x0, int y0, int x1, int y1, int c);
void gfx_rect(int x, int y, int w, int h, int c);
void gfx_fill_rect(int x, int y, int w, int h, int c);
void gfx_round_rect(int x, int y, int w, int h, int r, int c);
void gfx_fill_round_rect(int x, int y, int w, int h, int r, int c);
void gfx_circle(int cx, int cy, int r, int c);
void gfx_fill_circle(int cx, int cy, int r, int c);
void gfx_fill_ellipse(int cx, int cy, int rx, int ry, int c);
void gfx_fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, int c);

/* Mapa de bits: filas de izquierda a derecha, bit más significativo primero. */
void gfx_bitmap(int x, int y, int w, int h, const uint8_t *bits, int c);

/* Texto con fuente 5x7 (admite UTF-8: á é í ó ú ñ ü ¿ ¡ °).
 * scale = 1 -> 6 px por carácter, scale = 2 -> 12 px.  Devuelve el ancho dibujado. */
int gfx_text(int x, int y, const char *utf8, int scale, int c);
int gfx_text_width(const char *utf8, int scale);
void gfx_text_aligned(int x, int y, int w, const char *utf8, int scale, int c, gfx_align_t align);

/* Texto con ajuste de línea dentro de un ancho. Devuelve las líneas usadas.
 * Si no cabe en max_lines, la última línea termina en "..". */
int gfx_text_wrap(int x, int y, int w, int max_lines, int line_h, const char *utf8, int c);

/* Dígitos grandes estilo "robot" (0-9, ':' y ' '). h = alto en píxeles. */
int gfx_big_text(int x, int y, int h, const char *txt, int c);
int gfx_big_text_width(int h, const char *txt);

/* Barra de progreso redondeada (value 0..1). */
void gfx_progress(int x, int y, int w, int h, float value);
