/* Simulador en PC: dibuja todas las pantallas de la interfaz y las guarda como PBM.
 * Compilar desde firmware/sim:
 *   gcc -O1 -Wall -o sim_screens.exe sim_screens.c ../main/screens.c ../main/gfx.c \
 *       ../main/eyes.c ../main/font5x7.c ../main/weather_icons.c -lm
 */
#include <stdio.h>
#include <string.h>
#include "../main/gfx.h"
#include "../main/eyes.h"
#include "../main/screens.h"
#include "../main/weather.h"

static void dump(const char *name)
{
    char path[128];
    snprintf(path, sizeof path, "out/scr_%s.pbm", name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P1\n%d %d\n", GFX_W, GFX_H);
    for (int y = 0; y < GFX_H; y++) {
        for (int x = 0; x < GFX_W; x++) fputc(gfx_get_pixel(x, y) ? '1' : '0', f);
        fputc('\n', f);
    }
    fclose(f);
}

static void settle(eyes_expr_t e)
{
    eyes_init(1);
    eyes_set_idle(0);
    eyes_set_expression(e);
    uint32_t t = 0;
    for (int i = 0; i < 60; i++) { t += 33; eyes_update(t, 0.033f); }
    gfx_clear();
}

/* QR falso (patrón de prueba) de 29x29 para ver la maqueta */
static uint8_t qr[29 * 29];

int main(void)
{
    settle(EYES_NEUTRAL);
    scr_eyes(0.4f, false, true, 0);
    dump("01_eyes_pomo_badge");

    settle(EYES_ASLEEP);
    scr_eyes(-1, true, false, 1900);
    dump("02_eyes_night");

    settle(EYES_NEUTRAL);
    clock_vm_t c = {true, 9, 41, 7, false, 1, 21, 11, true, 12, WX_PARTLY, true, true};
    scr_clock(&c);
    dump("03_clock");

    settle(EYES_NEUTRAL);
    c.show_seconds = true; c.wx_valid = false; c.online = false;
    scr_clock(&c);
    dump("04_clock_secs_offline");

    const char *names[] = {"clear", "partly", "cloudy", "fog", "drizzle", "rain", "snow", "storm"};
    for (int k = 0; k < 8; k++) {
        settle(EYES_NEUTRAL);
        weather_vm_t w = {true, true, 21, 24, 12, k, k != 0, weather_desc(k == 0 ? 0 : k == 1 ? 2 : k == 2 ? 3 : k == 3 ? 45 : k == 4 ? 51 : k == 5 ? 63 : k == 6 ? 73 : 95), 30, "Madrid"};
        if (k == 0) w.is_day = true;
        scr_weather(&w);
        char n[32]; snprintf(n, sizeof n, "05_weather_%d_%s", k, names[k]);
        dump(n);
    }
    settle(EYES_NEUTRAL);
    weather_vm_t w0 = {true, false};
    scr_weather(&w0);
    dump("06_weather_nodata");

    settle(EYES_NEUTRAL);
    countdown_vm_t cd = {"Nuestro aniversario", 23};
    scr_countdown(&cd);
    dump("07_countdown");
    settle(EYES_LOVE);
    cd.days = 0;
    scr_countdown(&cd);
    dump("08_countdown_today");

    settle(EYES_NEUTRAL);
    today_vm_t td = {1, 21, 11, 3, 75, 2, "Llamar a mamá por su cumpleaños", "hoy 18:30"};
    scr_today(&td);
    dump("09_today");

    settle(EYES_FOCUSED);
    pomo_vm_t p = {1, 0, 18 * 60 + 42, 25 * 60, 2, 4, 0};
    scr_pomodoro(&p);
    dump("10_pomo_work");
    settle(EYES_HAPPY);
    p.phase = 1; p.remaining_s = 3 * 60 + 5; p.total_s = 300; p.done_in_cycle = 3;
    scr_pomodoro(&p);
    dump("11_pomo_break");
    settle(EYES_CURIOUS);
    p.state = 3; p.phase = 0; p.remaining_s = 0;
    scr_pomodoro(&p);
    dump("12_pomo_waiting");

    settle(EYES_NEUTRAL);
    tasks_vm_t tv = {0, 3, "Comprar flores para la cena del sábado con los amigos", "hoy 18:30", true, 9, 41};
    scr_tasks(&tv);
    dump("13_tasks_pending");
    settle(EYES_NEUTRAL);
    tv.index = 1; tv.pending = false; tv.title = "Regar las plantas"; tv.when = "mañana 09:00";
    scr_tasks(&tv);
    dump("14_tasks");
    settle(EYES_HAPPY);
    tasks_vm_t te = {0, 0, NULL, NULL, false, 9, 41};
    scr_tasks(&te);
    dump("15_tasks_empty");

    settle(EYES_EXCITED);
    scr_notify("Tomar la pastilla de la tarde", "18:30", 1, 0);
    dump("16_notify");

    settle(EYES_LOVE);
    scr_message("Te quiero ♥");
    dump("17_message_short");
    settle(EYES_LOVE);
    scr_message("¡Mucho ánimo con el examen de hoy! Seguro que te sale genial ♥");
    dump("18_message_long");

    settle(EYES_CURIOUS);
    scr_pin(482915, 87);
    dump("19_pin");

    for (int y = 0; y < 29; y++)
        for (int x = 0; x < 29; x++) {
            int f = (x < 7 && y < 7) || (x > 21 && y < 7) || (x < 7 && y > 21);
            int inner = f && ((x % 22) >= 2 && (x % 22) <= 4 && (y % 22) >= 2 && (y % 22) <= 4);
            int ring = f && ((x % 22) == 0 || (x % 22) == 6 || (y % 22) == 0 || (y % 22) == 6);
            qr[y * 29 + x] = f ? (ring || inner) : ((x * 7 + y * 13) % 5 < 2);
        }
    gfx_clear();
    scr_setup("DeskBuddy-A1B2", "48120937", false, qr, 29);
    dump("20_setup_qr");
    gfx_clear();
    scr_setup("DeskBuddy-A1B2", "48120937", true, qr, 29);
    dump("21_setup_details");

    settle(EYES_HAPPY);
    scr_eyes(-1, false, false, 0);
    scr_toast("¡Sesión completada!");
    dump("22_toast");
    settle(EYES_HAPPY);
    scr_info("Buddy", "192.168.1.137", "MiFibra-2A4C", "deskbuddy-a1b2");
    dump("23_info");
    settle(EYES_NEUTRAL);
    scr_info("Buddy", NULL, "", "deskbuddy-a1b2");
    dump("24_info_offline");
    return 0;
}
