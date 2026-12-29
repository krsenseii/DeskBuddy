/* Simulador en PC: dibuja cada expresión y la guarda como PBM. */
#include <stdio.h>
#include "../main/gfx.h"
#include "../main/eyes.h"

static void dump(const char *path)
{
    FILE *f = fopen(path, "wb");
    fprintf(f, "P1\n%d %d\n", GFX_W, GFX_H);
    for (int y = 0; y < GFX_H; y++) {
        for (int x = 0; x < GFX_W; x++) fputc(gfx_get_pixel(x, y) ? '1' : '0', f);
        fputc('\n', f);
    }
    fclose(f);
}

int main(void)
{
    char path[128];
    for (int e = 0; e < EYES_EXPR_COUNT; e++) {
        eyes_init(1);
        eyes_set_idle(0);
        eyes_set_expression((eyes_expr_t)e);
        uint32_t t = 0;
        for (int i = 0; i < 60; i++) { t += 33; eyes_update(t, 0.033f); }
        gfx_clear();
        eyes_draw(0, 0, 128, 64);
        snprintf(path, sizeof path, "out/eyes_%02d_%s.pbm", e, eyes_expr_name((eyes_expr_t)e));
        dump(path);
        /* versión compacta (para pantallas con reloj) */
        gfx_clear();
        eyes_draw(0, 0, 128, 28);
        gfx_hline(0, 29, 128, 1);
        snprintf(path, sizeof path, "out/compact_%02d_%s.pbm", e, eyes_expr_name((eyes_expr_t)e));
        dump(path);
    }
    /* mirando a un lado */
    eyes_init(1); eyes_set_idle(0); eyes_look(1.0f, -0.5f, 5000);
    uint32_t t = 0; for (int i = 0; i < 60; i++) { t += 33; eyes_update(t, 0.033f); }
    gfx_clear(); eyes_draw(0, 0, 128, 64); dump("out/eyes_look_right.pbm");
    return 0;
}
