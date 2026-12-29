/*
 * touch.c - Detección de gestos con un único sensor táctil.
 *
 * Se lee el pin cada 10 ms (no hace falta interrupción: el TTP223 ya filtra).
 * Máquina de estados:
 *   - Al soltar un toque corto se suma 1 al contador de toques.
 *   - Si pasa TOUCH_TAP_WINDOW_MS sin un nuevo toque, se emite TAP1/TAP2/TAP3.
 *   - Si se mantiene más de TOUCH_LONG_MS, se emite LONG y ese toque no cuenta.
 */
#include "touch.h"
#include "board.h"
#include "events.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "touch";

void touch_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PIN_TOUCH,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE, /* por si el sensor se desconecta */
    };
    gpio_config(&io);
}

bool touch_is_pressed(void)
{
    return gpio_get_level(PIN_TOUCH) == 1;
}

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void touch_task(void *arg)
{
    bool stable = touch_is_pressed();
    bool raw_last = stable;
    uint32_t raw_changed = now_ms();
    uint32_t press_start = 0;
    uint32_t last_release = 0;
    int taps = 0;
    bool long_sent = false;

    /* Si al arrancar ya se está tocando (gesto de reinicio), esperamos a que suelte */
    while (touch_is_pressed()) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    stable = false;
    raw_last = false;

    for (;;) {
        uint32_t t = now_ms();
        bool raw = touch_is_pressed();

        /* Antirrebote */
        if (raw != raw_last) {
            raw_last = raw;
            raw_changed = t;
        }
        if (raw != stable && (t - raw_changed) >= TOUCH_DEBOUNCE_MS) {
            stable = raw;
            if (stable) {
                press_start = t;
                long_sent = false;
                ui_post(EV_TOUCH, TOUCH_DOWN, 0, 0);
            } else {
                if (!long_sent) {
                    taps++;
                    last_release = t;
                }
            }
        }

        /* Pulsación larga */
        if (stable && !long_sent && (t - press_start) >= TOUCH_LONG_MS) {
            long_sent = true;
            taps = 0;
            ESP_LOGI(TAG, "gesto: pulsación larga");
            ui_post(EV_TOUCH, TOUCH_LONG, 0, 0);
        }

        /* Fin de la secuencia de toques */
        if (!stable && taps > 0 && (t - last_release) >= TOUCH_TAP_WINDOW_MS) {
            int n = taps > 3 ? 3 : taps;
            ESP_LOGI(TAG, "gesto: %d toque(s)", n);
            ui_post(EV_TOUCH, n == 1 ? TOUCH_TAP1 : (n == 2 ? TOUCH_TAP2 : TOUCH_TAP3), 0, 0);
            taps = 0;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void touch_start(void)
{
    xTaskCreate(touch_task, "touch", 2560, NULL, 6, NULL);
}
