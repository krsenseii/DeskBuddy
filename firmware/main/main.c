/*
 * main.c - Punto de entrada de Desk Buddy.
 *
 * Orden de arranque:
 *   1. NVS (memoria permanente) y ajustes
 *   2. Pantalla + gesto de reinicio WiFi (mantener el sensor 5 s al encender)
 *   3. Reloj, tareas, Pomodoro
 *   4. Interfaz y sensor táctil
 *   5. WiFi (o portal de configuración) y tiempo atmosférico
 */
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_event.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_log.h"

#include "board.h"
#include "storage.h"
#include "settings.h"
#include "sh1106.h"
#include "gfx.h"
#include "eyes.h"
#include "clock_mgr.h"
#include "touch.h"
#include "tasks.h"
#include "pomodoro.h"
#include "ui.h"
#include "wifi_mgr.h"
#include "weather.h"

static const char *TAG = "main";

#define RESET_HOLD_MS 5000

/* Si al encender se está tocando el sensor, cuenta 5 s: si no se suelta,
 * borra la WiFi guardada para volver a configurarla. */
static void check_reset_gesture(void)
{
    if (!touch_is_pressed()) {
        return;
    }
    ESP_LOGW(TAG, "Sensor pulsado al arrancar: ¿reinicio de WiFi?");
    for (int t = 0; t <= RESET_HOLD_MS; t += 50) {
        if (!touch_is_pressed()) {
            return; /* se ha soltado antes: arranque normal */
        }
        gfx_clear();
        gfx_text_aligned(0, 6, GFX_W, "Sigue tocando para", 1, GFX_WHITE, GFX_ALIGN_CENTER);
        gfx_text_aligned(0, 16, GFX_W, "borrar el WiFi", 1, GFX_WHITE, GFX_ALIGN_CENTER);
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", (RESET_HOLD_MS - t + 999) / 1000);
        gfx_text_aligned(0, 30, GFX_W, buf, 2, GFX_WHITE, GFX_ALIGN_CENTER);
        gfx_progress(10, 52, GFX_W - 20, 6, (float)t / RESET_HOLD_MS);
        sh1106_flush(gfx_buffer());
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    wifi_mgr_forget();
    gfx_clear();
    gfx_text_aligned(0, 22, GFX_W, "WiFi borrado", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(0, 34, GFX_W, "Reiniciando...", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    sh1106_flush(gfx_buffer());
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

void app_main(void)
{
    ESP_LOGI(TAG, "SRAND %s arrancando", DESKBUDDY_FW_VERSION);

    ESP_ERROR_CHECK(storage_init());
    settings_init();
    settings_t st;
    settings_get(&st);

    ESP_ERROR_CHECK(sh1106_init());
    sh1106_set_flip(st.flip);
    sh1106_set_contrast((uint8_t)(st.brightness * 255 / 100 ? st.brightness * 255 / 100 : 1));
    gfx_clear();
    sh1106_flush(gfx_buffer());

    touch_init();
    check_reset_gesture();

    eyes_init(esp_random());
    clock_init(st.tz);
    tasks_init();
    pomodoro_init();

    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ui_start();
    touch_start();
    wifi_mgr_start();
    weather_start();

    ESP_LOGI(TAG, "Listo");
}
