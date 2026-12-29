/*
 * weather_icons.c - Iconos del tiempo dibujados con primitivas (sin imágenes),
 * así se escalan a cualquier tamaño. No depende de ESP-IDF (lo usa el simulador).
 */
#include "weather.h"
#include "gfx.h"

#include <math.h>

static void sun(int cx, int cy, int r)
{
    gfx_fill_circle(cx, cy, r, GFX_WHITE);
    int r1 = r + 2 + r / 4;
    int r2 = r1 + 1 + r / 3;
    for (int i = 0; i < 8; i++) {
        float a = (float)i * 3.14159265f / 4.0f;
        gfx_line(cx + (int)lroundf(cosf(a) * r1), cy + (int)lroundf(sinf(a) * r1),
                 cx + (int)lroundf(cosf(a) * r2), cy + (int)lroundf(sinf(a) * r2), GFX_WHITE);
    }
}

static void moon(int cx, int cy, int r)
{
    gfx_fill_circle(cx, cy, r, GFX_WHITE);
    gfx_fill_circle(cx + r / 2 + 1, cy - r / 3, r - 1, GFX_BLACK);
}

/* Nube: tres círculos y una base plana. (x, y) = esquina superior izquierda. */
static void cloud(int x, int y, int w, int h, int fill)
{
    int r1 = h * 3 / 8;
    int r2 = h / 2;
    int base = y + h - r1 - 1;
    int col = fill ? GFX_WHITE : GFX_BLACK;
    /* contorno negro alrededor para separarla del sol */
    if (fill) {
        gfx_fill_circle(x + r1, base, r1 + 1, GFX_BLACK);
        gfx_fill_circle(x + w / 2 - 1, y + r2, r2 + 1, GFX_BLACK);
        gfx_fill_circle(x + w - r1 - 1, base, r1 + 1, GFX_BLACK);
        gfx_fill_rect(x - 1, base, w + 2, r1 + 2, GFX_BLACK);
    }
    gfx_fill_circle(x + r1, base, r1, col);
    gfx_fill_circle(x + w / 2 - 1, y + r2, r2, col);
    gfx_fill_circle(x + w - r1 - 1, base, r1, col);
    gfx_fill_rect(x + r1, base, w - 2 * r1, r1 + 1, col);
}

void weather_draw_icon(int x, int y, int size, wx_kind_t kind, bool is_day)
{
    int s = size;
    switch (kind) {
    case WX_CLEAR:
        if (is_day) {
            sun(x + s / 2, y + s / 2, s / 4);
        } else {
            moon(x + s / 2, y + s / 2, s * 3 / 8);
        }
        break;
    case WX_PARTLY:
        if (is_day) {
            sun(x + s / 3, y + s / 3, s / 6 + 1);
        } else {
            moon(x + s / 3, y + s / 3, s / 4);
        }
        cloud(x + s / 4, y + s / 3, s * 3 / 4, s / 2, 1);
        break;
    case WX_CLOUDY:
        cloud(x, y + s / 5, s, s * 3 / 5, 1);
        break;
    case WX_FOG:
        cloud(x + s / 8, y, s * 3 / 4, s / 2, 1);
        for (int i = 0; i < 3; i++) {
            int yy = y + s / 2 + 3 + i * (s / 7 + 1);
            gfx_hline(x + (i & 1) * 3, yy, s - 3, GFX_WHITE);
        }
        break;
    case WX_DRIZZLE:
    case WX_RAIN: {
        cloud(x, y, s, s / 2 + 2, 1);
        int drops = kind == WX_RAIN ? 4 : 3;
        for (int i = 0; i < drops; i++) {
            int dx = x + s / 6 + i * (s * 2 / 3) / (drops - 1);
            int dy = y + s / 2 + 4 + (i & 1) * 2;
            int len = kind == WX_RAIN ? s / 5 + 1 : 2;
            gfx_line(dx, dy, dx - len / 2, dy + len, GFX_WHITE);
        }
        break;
    }
    case WX_SNOW:
        cloud(x, y, s, s / 2 + 2, 1);
        for (int i = 0; i < 3; i++) {
            int dx = x + s / 5 + i * s * 3 / 10;
            int dy = y + s / 2 + 6 + (i & 1) * 3;
            gfx_hline(dx - 1, dy, 3, GFX_WHITE);
            gfx_vline(dx, dy - 1, 3, GFX_WHITE);
        }
        break;
    case WX_STORM: {
        cloud(x, y, s, s / 2 + 2, 1);
        int bx = x + s / 2;
        int by = y + s / 2 + 3;
        int bh = s / 2 - 3;
        gfx_fill_triangle(bx + 1, by, bx - 3, by + bh / 2 + 1, bx + 1, by + bh / 2 + 1, GFX_WHITE);
        gfx_fill_triangle(bx - 1, by + bh / 2, bx + 3, by + bh / 2, bx - 2, by + bh, GFX_WHITE);
        break;
    }
    }
}

wx_kind_t weather_kind(int c)
{
    if (c == 0 || c == 1) {
        return WX_CLEAR;
    }
    if (c == 2) {
        return WX_PARTLY;
    }
    if (c == 3) {
        return WX_CLOUDY;
    }
    if (c == 45 || c == 48) {
        return WX_FOG;
    }
    if (c >= 51 && c <= 57) {
        return WX_DRIZZLE;
    }
    if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) {
        return WX_RAIN;
    }
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) {
        return WX_SNOW;
    }
    if (c >= 95) {
        return WX_STORM;
    }
    return WX_CLOUDY;
}

const char *weather_desc(int c)
{
    switch (weather_kind(c)) {
    case WX_CLEAR:
        return "Despejado";
    case WX_PARTLY:
        return "Algo nuboso";
    case WX_CLOUDY:
        return "Nublado";
    case WX_FOG:
        return "Niebla";
    case WX_DRIZZLE:
        return "Llovizna";
    case WX_RAIN:
        return "Lluvia";
    case WX_SNOW:
        return "Nieve";
    case WX_STORM:
        return "Tormenta";
    }
    return "";
}
