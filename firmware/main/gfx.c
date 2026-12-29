/*
 * gfx.c - Primitivas de dibujo 1 bpp. Sin dependencias de ESP-IDF.
 */
#include "gfx.h"
#include "font5x7.h"

#include <string.h>
#include <stdlib.h>
#include <math.h>

static uint8_t s_fb[GFX_W * GFX_H / 8];

uint8_t *gfx_buffer(void)
{
    return s_fb;
}

void gfx_clear(void)
{
    memset(s_fb, 0, sizeof(s_fb));
}

void gfx_pixel(int x, int y, int c)
{
    if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H) {
        return;
    }
    uint8_t *b = &s_fb[(y >> 3) * GFX_W + x];
    uint8_t m = (uint8_t)(1u << (y & 7));
    if (c == GFX_WHITE) {
        *b |= m;
    } else if (c == GFX_BLACK) {
        *b &= (uint8_t)~m;
    } else {
        *b ^= m;
    }
}

bool gfx_get_pixel(int x, int y)
{
    if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H) {
        return false;
    }
    return (s_fb[(y >> 3) * GFX_W + x] >> (y & 7)) & 1;
}

void gfx_hline(int x, int y, int w, int c)
{
    if (w < 0) {
        x += w + 1;
        w = -w;
    }
    for (int i = 0; i < w; i++) {
        gfx_pixel(x + i, y, c);
    }
}

void gfx_vline(int x, int y, int h, int c)
{
    if (h < 0) {
        y += h + 1;
        h = -h;
    }
    for (int i = 0; i < h; i++) {
        gfx_pixel(x, y + i, c);
    }
}

void gfx_line(int x0, int y0, int x1, int y1, int c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void gfx_rect(int x, int y, int w, int h, int c)
{
    gfx_hline(x, y, w, c);
    gfx_hline(x, y + h - 1, w, c);
    gfx_vline(x, y + 1, h - 2, c);
    gfx_vline(x + w - 1, y + 1, h - 2, c);
}

void gfx_fill_rect(int x, int y, int w, int h, int c)
{
    for (int j = 0; j < h; j++) {
        gfx_hline(x, y + j, w, c);
    }
}

/* Rectángulo redondeado relleno: cada fila se calcula con la ecuación del círculo
 * en las esquinas, así el resultado es simétrico para cualquier radio. */
void gfx_fill_round_rect(int x, int y, int w, int h, int r, int c)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    int maxr = (w < h ? w : h) / 2;
    if (r > maxr) {
        r = maxr;
    }
    if (r < 0) {
        r = 0;
    }
    for (int j = 0; j < h; j++) {
        int inset = 0;
        int dy = -1;
        if (j < r) {
            dy = r - j;
        } else if (j >= h - r) {
            dy = j - (h - r - 1);
        }
        if (dy > 0) {
            /* distancia horizontal dentro del círculo de radio r a la altura dy-0.5 */
            float fy = (float)dy - 0.5f;
            float fx2 = (float)(r * r) - fy * fy;
            int fx = 0;
            if (fx2 > 0) {
                /* raíz cuadrada entera suficientemente precisa para radios pequeños */
                while ((float)((fx + 1) * (fx + 1)) <= fx2) {
                    fx++;
                }
            }
            inset = r - fx;
        }
        gfx_hline(x + inset, y + j, w - 2 * inset, c);
    }
}

void gfx_round_rect(int x, int y, int w, int h, int r, int c)
{
    int maxr = (w < h ? w : h) / 2;
    if (r > maxr) {
        r = maxr;
    }
    gfx_hline(x + r, y, w - 2 * r, c);
    gfx_hline(x + r, y + h - 1, w - 2 * r, c);
    gfx_vline(x, y + r, h - 2 * r, c);
    gfx_vline(x + w - 1, y + r, h - 2 * r, c);
    /* esquinas con Bresenham */
    int f = 1 - r, ddx = 1, ddy = -2 * r, px = 0, py = r;
    int cx0 = x + r, cx1 = x + w - r - 1, cy0 = y + r, cy1 = y + h - r - 1;
    while (px <= py) {
        gfx_pixel(cx0 - px, cy0 - py, c);
        gfx_pixel(cx0 - py, cy0 - px, c);
        gfx_pixel(cx1 + px, cy0 - py, c);
        gfx_pixel(cx1 + py, cy0 - px, c);
        gfx_pixel(cx0 - px, cy1 + py, c);
        gfx_pixel(cx0 - py, cy1 + px, c);
        gfx_pixel(cx1 + px, cy1 + py, c);
        gfx_pixel(cx1 + py, cy1 + px, c);
        if (f >= 0) {
            py--;
            ddy += 2;
            f += ddy;
        }
        px++;
        ddx += 2;
        f += ddx;
    }
}

void gfx_circle(int cx, int cy, int r, int c)
{
    int f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
    gfx_pixel(cx, cy + r, c);
    gfx_pixel(cx, cy - r, c);
    gfx_pixel(cx + r, cy, c);
    gfx_pixel(cx - r, cy, c);
    while (x < y) {
        if (f >= 0) {
            y--;
            ddy += 2;
            f += ddy;
        }
        x++;
        ddx += 2;
        f += ddx;
        gfx_pixel(cx + x, cy + y, c);
        gfx_pixel(cx - x, cy + y, c);
        gfx_pixel(cx + x, cy - y, c);
        gfx_pixel(cx - x, cy - y, c);
        gfx_pixel(cx + y, cy + x, c);
        gfx_pixel(cx - y, cy + x, c);
        gfx_pixel(cx + y, cy - x, c);
        gfx_pixel(cx - y, cy - x, c);
    }
}

void gfx_fill_circle(int cx, int cy, int r, int c)
{
    gfx_fill_ellipse(cx, cy, r, r, c);
}

void gfx_fill_ellipse(int cx, int cy, int rx, int ry, int c)
{
    if (rx <= 0 || ry <= 0) {
        return;
    }
    /* Se usa radio + 0.5 para que el borde quede suave y sin píxeles sueltos */
    float frx = (float)rx + 0.5f, fry = (float)ry + 0.5f;
    for (int dy = -ry; dy <= ry; dy++) {
        float v = 1.0f - ((float)dy * (float)dy) / (fry * fry);
        if (v <= 0) {
            continue;
        }
        float half = frx * sqrtf(v);
        int dx = (int)(half - 0.5f + 0.5f);
        if (half < 0.5f) {
            continue;
        }
        gfx_hline(cx - dx, cy + dy, 2 * dx + 1, c);
    }
}

static void swap_int(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

void gfx_fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, int c)
{
    /* ordenar por y */
    if (y0 > y1) {
        swap_int(&y0, &y1);
        swap_int(&x0, &x1);
    }
    if (y1 > y2) {
        swap_int(&y1, &y2);
        swap_int(&x1, &x2);
    }
    if (y0 > y1) {
        swap_int(&y0, &y1);
        swap_int(&x0, &x1);
    }
    if (y0 == y2) {
        int a = x0, b = x0;
        if (x1 < a) a = x1; else if (x1 > b) b = x1;
        if (x2 < a) a = x2; else if (x2 > b) b = x2;
        gfx_hline(a, y0, b - a + 1, c);
        return;
    }
    for (int y = y0; y <= y2; y++) {
        int xa, xb;
        /* lado largo 0->2 */
        xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        if (y < y1) {
            xb = (y1 == y0) ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
        } else {
            xb = (y2 == y1) ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        }
        if (xa > xb) {
            swap_int(&xa, &xb);
        }
        gfx_hline(xa, y, xb - xa + 1, c);
    }
}

void gfx_bitmap(int x, int y, int w, int h, const uint8_t *bits, int c)
{
    int stride = (w + 7) / 8;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            if (bits[j * stride + i / 8] & (0x80 >> (i & 7))) {
                gfx_pixel(x + i, y + j, c);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Texto                                                               */
/* ------------------------------------------------------------------ */

/* Decodifica un carácter UTF-8 y avanza el puntero. */
static uint32_t utf8_next(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t cp;
    if (s[0] < 0x80) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        cp = ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
             ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        *p += 4;
    } else {
        cp = '?';
        *p += 1;
    }
    return cp;
}

static void draw_glyph(int x, int y, uint32_t cp, int scale, int c)
{
    const uint8_t *g = font5x7_glyph(cp);
    for (int col = 0; col < 5; col++) {
        uint8_t bits = g[col];
        for (int row = 0; row < 8; row++) {
            if (bits & (1u << row)) {
                if (scale == 1) {
                    gfx_pixel(x + col, y + row, c);
                } else {
                    gfx_fill_rect(x + col * scale, y + row * scale, scale, scale, c);
                }
            }
        }
    }
}

int gfx_text(int x, int y, const char *s, int scale, int c)
{
    int x0 = x;
    if (scale < 1) {
        scale = 1;
    }
    while (*s) {
        uint32_t cp = utf8_next(&s);
        if (cp == '\n') {
            continue;
        }
        draw_glyph(x, y, cp, scale, c);
        x += 6 * scale;
    }
    return x - x0;
}

int gfx_text_width(const char *s, int scale)
{
    int n = 0;
    if (scale < 1) {
        scale = 1;
    }
    while (*s) {
        uint32_t cp = utf8_next(&s);
        if (cp != '\n') {
            n++;
        }
    }
    return n == 0 ? 0 : n * 6 * scale - scale; /* sin el espacio final */
}

void gfx_text_aligned(int x, int y, int w, const char *s, int scale, int c, gfx_align_t align)
{
    int tw = gfx_text_width(s, scale);
    if (align == GFX_ALIGN_CENTER) {
        x += (w - tw) / 2;
    } else if (align == GFX_ALIGN_RIGHT) {
        x += w - tw;
    }
    gfx_text(x, y, s, scale, c);
}

#define WRAP_MAX_CHARS 160

int gfx_text_wrap(int x, int y, int w, int max_lines, int line_h, const char *s, int c)
{
    uint32_t cps[WRAP_MAX_CHARS];
    int n = 0;
    while (*s && n < WRAP_MAX_CHARS) {
        cps[n++] = utf8_next(&s);
    }
    int per_line = (w + 1) / 6;
    if (per_line < 1) {
        return 0;
    }

    int line = 0, i = 0;
    while (i < n && line < max_lines) {
        while (i < n && cps[i] == ' ') {
            i++; /* sin espacios al principio de línea */
        }
        if (i >= n) {
            break;
        }
        int end = i + per_line;
        int brk;
        bool more = true;
        if (end >= n) {
            brk = n;
            more = false;
        } else {
            /* buscar el último espacio para no cortar palabras */
            brk = end;
            for (int k = end; k > i; k--) {
                if (cps[k] == ' ' || cps[k] == '\n') {
                    brk = k;
                    break;
                }
            }
        }
        /* saltos de línea explícitos */
        for (int k = i; k < brk; k++) {
            if (cps[k] == '\n') {
                brk = k;
                more = true;
                break;
            }
        }
        bool last = (line == max_lines - 1);
        int len = brk - i;
        bool truncated = last && more;
        int cx = x;
        for (int k = 0; k < len; k++) {
            if (truncated && k >= per_line - 2) {
                break;
            }
            draw_glyph(cx, y + line * line_h, cps[i + k], 1, c);
            cx += 6;
        }
        if (truncated) {
            draw_glyph(cx, y + line * line_h, '.', 1, c);
            draw_glyph(cx + 4, y + line * line_h, '.', 1, c);
        }
        i = brk;
        if (i < n && cps[i] == '\n') {
            i++;
        }
        line++;
    }
    return line;
}

/* ------------------------------------------------------------------ */
/* Dígitos grandes (7 segmentos con esquinas redondeadas)              */
/* ------------------------------------------------------------------ */

static const uint8_t s_seg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

static int big_digit_w(int h)
{
    return (h * 11 + 10) / 20; /* ~0.55 * h */
}

static int big_thick(int h)
{
    int t = h / 7;
    return t < 2 ? 2 : t;
}

static int big_gap(int h)
{
    int g = h / 7;
    return g < 2 ? 2 : g;
}

static int big_char_w(int h, char ch)
{
    if (ch == ':') {
        return big_thick(h);
    }
    if (ch == ' ') {
        return big_digit_w(h) / 2;
    }
    return big_digit_w(h);
}

static void big_digit(int x, int y, int h, uint8_t segs, int c)
{
    int w = big_digit_w(h);
    int t = big_thick(h);
    int r = t / 2;
    int mid = (h - t) / 2;
    int upper = mid + t;      /* alto de los segmentos verticales de arriba */
    int lower = h - mid;      /* alto de los de abajo */
    if (segs & 0x01) gfx_fill_round_rect(x, y, w, t, r, c);                 /* a */
    if (segs & 0x02) gfx_fill_round_rect(x + w - t, y, t, upper, r, c);     /* b */
    if (segs & 0x04) gfx_fill_round_rect(x + w - t, y + mid, t, lower, r, c); /* c */
    if (segs & 0x08) gfx_fill_round_rect(x, y + h - t, w, t, r, c);         /* d */
    if (segs & 0x10) gfx_fill_round_rect(x, y + mid, t, lower, r, c);       /* e */
    if (segs & 0x20) gfx_fill_round_rect(x, y, t, upper, r, c);             /* f */
    if (segs & 0x40) gfx_fill_round_rect(x, y + mid, w, t, r, c);           /* g */
}

int gfx_big_text_width(int h, const char *txt)
{
    int w = 0;
    for (const char *p = txt; *p; p++) {
        if (p != txt) {
            w += big_gap(h);
        }
        w += big_char_w(h, *p);
    }
    return w;
}

int gfx_big_text(int x, int y, int h, const char *txt, int c)
{
    int x0 = x;
    for (const char *p = txt; *p; p++) {
        if (p != txt) {
            x += big_gap(h);
        }
        char ch = *p;
        if (ch >= '0' && ch <= '9') {
            big_digit(x, y, h, s_seg[ch - '0'], c);
        } else if (ch == '-') {
            big_digit(x, y, h, 0x40, c);
        } else if (ch == ':') {
            int t = big_thick(h);
            /* cuadraditos simples: con t pequeño un rectángulo redondeado desaparece */
            gfx_fill_rect(x, y + h / 4, t, t, c);
            gfx_fill_rect(x, y + h - h / 4 - t, t, t, c);
        }
        x += big_char_w(h, ch);
    }
    return x - x0;
}

void gfx_progress(int x, int y, int w, int h, float v)
{
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    gfx_round_rect(x, y, w, h, h / 2, GFX_WHITE);
    int iw = (int)((w - 4) * v + 0.5f);
    if (iw > 0) {
        gfx_fill_round_rect(x + 2, y + 2, iw, h - 4, (h - 4) / 2, GFX_WHITE);
    }
}
