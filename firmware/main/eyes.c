/*
 * eyes.c - Animación procedural de los ojos.
 *
 * Cada ojo se describe con una "forma" (eye_shape_t). Para cada expresión hay
 * una forma objetivo y en cada fotograma la forma actual se acerca un poco a
 * ella (interpolación exponencial). Encima van tres animaciones independientes:
 *   - parpadeo  (multiplica la altura)
 *   - mirada    (desplaza los dos ojos)
 *   - rebote    (muelle vertical para los saltitos de alegría)
 */
#include "eyes.h"
#include "gfx.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>

typedef struct {
    float w;        /* escala de ancho (1 = normal)                 */
    float h;        /* escala de alto                               */
    float round;    /* redondez de las esquinas 0..1                */
    float lid_in;   /* párpado superior, lado interior (0..1 del alto) */
    float lid_out;  /* párpado superior, lado exterior              */
    float lid_bot;  /* recorte inferior en arco (ojos felices)      */
    float dy;       /* desplazamiento vertical (fracción del alto)  */
} eye_shape_t;

/* Proporciones base para una zona de 64 px de alto */
#define BASE_W    36.0f
#define BASE_H    40.0f
#define BASE_GAP  20.0f
#define GAZE_DX   15.0f
#define GAZE_DY    8.0f

static eye_shape_t s_cur[2], s_tgt[2];
static eyes_expr_t s_base = EYES_NEUTRAL;
static eyes_expr_t s_expr = EYES_NEUTRAL;
static uint32_t s_expr_until;

static float s_gx, s_gy, s_gtx, s_gty;
static uint32_t s_gaze_hold_until;
static uint32_t s_next_gaze;

static bool s_blinking;
static uint32_t s_blink_start;
static uint32_t s_next_blink;
static bool s_double_blink;
static float s_open = 1.0f;

static float s_bounce_y, s_bounce_v;
static uint32_t s_next_hop;
static float s_love_pulse;
static float s_love_amount;   /* 0 = ojos normales, 1 = corazones */

static bool s_idle = true;
static uint32_t s_now;
static uint32_t s_rng = 12345;

static uint32_t rnd(void)
{
    /* xorshift32: suficiente para animaciones */
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static float frand(float a, float b)
{
    return a + (b - a) * (float)(rnd() % 10000) / 10000.0f;
}

static const eye_shape_t SHAPE_NORMAL = {1.0f, 1.0f, 0.78f, 0, 0, 0, 0};

static void shapes_for(eyes_expr_t e, eye_shape_t out[2])
{
    out[0] = SHAPE_NORMAL;
    out[1] = SHAPE_NORMAL;
    switch (e) {
    case EYES_HAPPY:
    case EYES_EXCITED:
        for (int i = 0; i < 2; i++) {
            out[i].lid_bot = 0.52f;
            out[i].round = 1.0f;
            out[i].w = 1.08f;
            out[i].dy = -0.04f;
        }
        break;
    case EYES_SAD:
        for (int i = 0; i < 2; i++) {
            out[i].lid_out = 0.48f;
            out[i].lid_in = 0.05f;
            out[i].h = 0.92f;
            out[i].dy = 0.10f;
        }
        break;
    case EYES_FOCUSED:
        for (int i = 0; i < 2; i++) {
            out[i].lid_in = 0.40f;
            out[i].lid_out = 0.10f;
            out[i].h = 0.92f;
        }
        break;
    case EYES_SURPRISED:
        for (int i = 0; i < 2; i++) {
            out[i].w = 1.12f;
            out[i].h = 1.12f;
            out[i].round = 1.0f;
        }
        break;
    case EYES_SLEEPY:
        for (int i = 0; i < 2; i++) {
            out[i].lid_in = 0.50f;
            out[i].lid_out = 0.50f;
            out[i].dy = 0.06f;
        }
        break;
    case EYES_ASLEEP:
        for (int i = 0; i < 2; i++) {
            out[i].h = 0.06f;
            out[i].dy = 0.15f;
        }
        break;
    case EYES_WINK:
        out[1].lid_bot = 0.55f;
        out[1].round = 1.0f;
        out[1].h = 0.75f;
        out[0].w = 1.05f;
        break;
    case EYES_SUSPICIOUS:
        out[0].lid_in = 0.42f;
        out[0].lid_out = 0.42f;
        out[1].lid_in = 0.15f;
        out[1].lid_out = 0.15f;
        out[0].h = 0.9f;
        break;
    case EYES_CURIOUS:
        out[0].w = 1.10f;
        out[0].h = 1.12f;
        out[1].w = 0.88f;
        out[1].h = 0.80f;
        out[1].lid_in = 0.12f;
        break;
    case EYES_LOVE:
    case EYES_NEUTRAL:
    default:
        break;
    }
}

static void apply_expression(eyes_expr_t e)
{
    s_expr = e;
    shapes_for(e, s_tgt);
    if (e == EYES_SURPRISED || e == EYES_EXCITED) {
        eyes_bounce();
    }
}

void eyes_init(uint32_t seed)
{
    s_rng = seed ? seed : 12345;
    shapes_for(EYES_NEUTRAL, s_cur);
    shapes_for(EYES_NEUTRAL, s_tgt);
    s_next_blink = 1500;
    s_next_gaze = 2500;
}

void eyes_set_expression(eyes_expr_t e)
{
    s_base = e;
    if (s_expr_until == 0) {
        apply_expression(e);
    }
}

eyes_expr_t eyes_get_expression(void)
{
    return s_expr;
}

void eyes_flash_expression(eyes_expr_t e, uint32_t ms)
{
    s_expr_until = s_now + ms;
    if (s_expr_until == 0) {
        s_expr_until = 1;
    }
    apply_expression(e);
}

void eyes_look(float x, float y, uint32_t hold_ms)
{
    s_gtx = x;
    s_gty = y;
    s_gaze_hold_until = s_now + hold_ms;
}

void eyes_blink(void)
{
    if (!s_blinking) {
        s_blinking = true;
        s_blink_start = s_now;
    }
}

void eyes_bounce(void)
{
    s_bounce_v = -55.0f;
}

void eyes_set_idle(bool enabled)
{
    s_idle = enabled;
}

static float approach(float cur, float tgt, float k)
{
    return cur + (tgt - cur) * k;
}

void eyes_update(uint32_t now, float dt)
{
    s_now = now;
    if (dt > 0.1f) {
        dt = 0.1f;
    }

    /* Fin de una expresión temporal */
    if (s_expr_until && (int32_t)(now - s_expr_until) >= 0) {
        s_expr_until = 0;
        apply_expression(s_base);
    }

    /* Forma de los ojos */
    float k = 1.0f - expf(-dt * 14.0f);
    for (int i = 0; i < 2; i++) {
        s_cur[i].w = approach(s_cur[i].w, s_tgt[i].w, k);
        s_cur[i].h = approach(s_cur[i].h, s_tgt[i].h, k);
        s_cur[i].round = approach(s_cur[i].round, s_tgt[i].round, k);
        s_cur[i].lid_in = approach(s_cur[i].lid_in, s_tgt[i].lid_in, k);
        s_cur[i].lid_out = approach(s_cur[i].lid_out, s_tgt[i].lid_out, k);
        s_cur[i].lid_bot = approach(s_cur[i].lid_bot, s_tgt[i].lid_bot, k);
        s_cur[i].dy = approach(s_cur[i].dy, s_tgt[i].dy, k);
    }
    s_love_amount = approach(s_love_amount, s_expr == EYES_LOVE ? 1.0f : 0.0f, 1.0f - expf(-dt * 10.0f));
    s_love_pulse += dt * 6.0f;

    bool asleep = (s_expr == EYES_ASLEEP);

    /* Parpadeo: cierra en 70 ms, abre en 90 ms */
    if (s_idle && !asleep && !s_blinking && (int32_t)(now - s_next_blink) >= 0) {
        eyes_blink();
        s_double_blink = (rnd() % 6) == 0;
    }
    if (s_blinking) {
        uint32_t t = now - s_blink_start;
        if (t < 70) {
            s_open = 1.0f - (float)t / 70.0f;
        } else if (t < 160) {
            s_open = (float)(t - 70) / 90.0f;
        } else {
            s_open = 1.0f;
            s_blinking = false;
            if (s_double_blink) {
                s_double_blink = false;
                s_next_blink = now + 120;
            } else {
                s_next_blink = now + 1800 + rnd() % 4200;
            }
        }
    }

    /* Mirada aleatoria */
    if (s_idle && !asleep && (int32_t)(now - s_gaze_hold_until) >= 0 &&
        (int32_t)(now - s_next_gaze) >= 0) {
        if (rnd() % 100 < 40) {
            s_gtx = 0;
            s_gty = 0;
        } else {
            s_gtx = frand(-1.0f, 1.0f);
            s_gty = frand(-0.8f, 0.8f);
        }
        s_next_gaze = now + 1200 + rnd() % 3300;
    }
    if (asleep) {
        s_gtx = 0;
        s_gty = 0;
    }
    float kg = 1.0f - expf(-dt * 16.0f);
    s_gx = approach(s_gx, s_gtx, kg);
    s_gy = approach(s_gy, s_gty, kg);

    /* Saltitos continuos cuando está emocionado */
    if (s_expr == EYES_EXCITED && (int32_t)(now - s_next_hop) >= 0) {
        eyes_bounce();
        s_next_hop = now + 450;
    }

    /* Muelle del rebote */
    float acc = -260.0f * s_bounce_y - 14.0f * s_bounce_v;
    s_bounce_v += acc * dt;
    s_bounce_y += s_bounce_v * dt;
}

/* ------------------------------------------------------------------ */
/* Dibujo                                                              */
/* ------------------------------------------------------------------ */

static int iround(float v)
{
    return (int)floorf(v + 0.5f);
}

static void draw_heart(float cx, float cy, float size)
{
    float r = size * 0.27f;
    float cyc = cy - size * 0.12f;
    gfx_fill_circle(iround(cx - r * 0.95f), iround(cyc), iround(r), GFX_WHITE);
    gfx_fill_circle(iround(cx + r * 0.95f), iround(cyc), iround(r), GFX_WHITE);
    gfx_fill_triangle(iround(cx - r * 1.95f), iround(cyc + r * 0.25f),
                      iround(cx + r * 1.95f), iround(cyc + r * 0.25f),
                      iround(cx), iround(cy + size * 0.48f), GFX_WHITE);
}

/* Ojo cerrado relajado: una curva suave en forma de "u" */
static void draw_closed(float cx, float cy, float w, float thick)
{
    int x0 = iround(cx - w / 2), x1 = iround(cx + w / 2);
    float half = w / 2;
    for (int x = x0; x <= x1; x++) {
        float u = ((float)x - cx) / half;
        float y = cy + (1.0f - u * u) * w * 0.14f;
        for (int t = 0; t < (int)thick; t++) {
            gfx_pixel(x, iround(y) + t, GFX_WHITE);
        }
    }
}

static void draw_eye(int idx, float cx, float cy, float w, float h, const eye_shape_t *sh, float s)
{
    int wi = iround(w), hi = iround(h);
    int x0 = iround(cx - w / 2), y0 = iround(cy - h / 2);

    if (s_love_amount > 0.5f) {
        float pulse = 1.0f + 0.06f * sinf(s_love_pulse);
        float size = BASE_W * s * 1.25f * pulse * (0.5f + 0.5f * s_love_amount);
        draw_heart(cx, cy, size);
        return;
    }

    if (hi < 4) {
        /* ojo cerrado */
        float thick = s > 0.7f ? 3.0f : 2.0f;
        if (s_expr == EYES_ASLEEP) {
            draw_closed(cx, cy, w, thick);
        } else {
            gfx_fill_round_rect(x0, iround(cy - thick / 2), wi, (int)thick, 1, GFX_WHITE);
        }
        return;
    }

    int r = iround(sh->round * (float)(wi < hi ? wi : hi) / 2.0f);
    gfx_fill_round_rect(x0, y0, wi, hi, r, GFX_WHITE);

    /* Párpado superior: un cuadrilátero negro con el borde inferior inclinado */
    float lid_left = (idx == 0) ? sh->lid_out : sh->lid_in;
    float lid_right = (idx == 0) ? sh->lid_in : sh->lid_out;
    if (lid_left > 0.02f || lid_right > 0.02f) {
        int yl = y0 + iround((float)hi * lid_left);
        int yr = y0 + iround((float)hi * lid_right);
        int xl = x0 - 2, xr = x0 + wi + 1;
        gfx_fill_triangle(xl, y0 - 2, xr, y0 - 2, xr, yr, GFX_BLACK);
        gfx_fill_triangle(xl, y0 - 2, xr, yr, xl, yl, GFX_BLACK);
    }

    /* Recorte inferior en arco: deja el ojo con forma de "^" (felicidad) */
    if (sh->lid_bot > 0.02f) {
        float ry = (float)hi * (sh->lid_bot + 0.30f);
        float ecy = (float)(y0 + hi) + (float)hi * 0.30f;
        gfx_fill_ellipse(iround(cx), iround(ecy), iround((float)wi * 0.90f), iround(ry), GFX_BLACK);
    }
}

void eyes_draw(int x, int y, int w, int h)
{
    float s = (float)h / 64.0f;
    float cx = (float)x + (float)w / 2.0f + s_gx * GAZE_DX * s;
    float cy = (float)y + (float)h / 2.0f + s_gy * GAZE_DY * s + s_bounce_y * s;

    for (int i = 0; i < 2; i++) {
        const eye_shape_t *sh = &s_cur[i];
        /* perspectiva: el ojo hacia el que se mira se ve un poco más grande */
        float side = (i == 0) ? -1.0f : 1.0f;
        float persp = 1.0f + 0.07f * s_gx * side;
        float ew = BASE_W * s * sh->w * persp;
        float eh = BASE_H * s * sh->h * persp * s_open;
        float ex = cx + side * (BASE_GAP * s / 2.0f + BASE_W * s / 2.0f);
        float ey = cy + sh->dy * BASE_H * s;
        draw_eye(i, ex, ey, ew, eh, sh, s);
    }
}

static const char *const s_names[EYES_EXPR_COUNT] = {
    "neutral", "happy", "sad", "focused", "surprised", "sleepy",
    "asleep", "love", "wink", "suspicious", "curious", "excited",
};

const char *eyes_expr_name(eyes_expr_t e)
{
    return (e < EYES_EXPR_COUNT) ? s_names[e] : "neutral";
}

eyes_expr_t eyes_expr_from_name(const char *name)
{
    for (int i = 0; i < EYES_EXPR_COUNT; i++) {
        if (name && strcmp(name, s_names[i]) == 0) {
            return (eyes_expr_t)i;
        }
    }
    return EYES_NEUTRAL;
}
