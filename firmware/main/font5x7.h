/*
 * font5x7.h - Fuente clásica 5x7 por columnas (bit0 = fila superior).
 */
#pragma once

#include <stdint.h>

/* Devuelve los 5 bytes (columnas) del glifo para un código Unicode.
 * Los caracteres desconocidos se muestran como '?'. */
const uint8_t *font5x7_glyph(uint32_t codepoint);
