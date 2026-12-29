/*
 * sh1106.c - Driver SPI para OLED SH1106 128x64.
 *
 * Diferencia importante con el SSD1306: el SH1106 tiene 132 columnas de RAM
 * y el panel de 128 píxeles está centrado, por eso cada página se escribe
 * empezando en la columna 2.
 */
#include "sh1106.h"
#include "board.h"

#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "sh1106";
static spi_device_handle_t s_spi;

#define SH1106_COL_OFFSET 2

/* Envía bytes como comandos (DC = 0) o como datos (DC = 1). */
static void send(const uint8_t *buf, size_t len, bool is_data)
{
    if (len == 0) {
        return;
    }
    gpio_set_level(PIN_OLED_DC, is_data ? 1 : 0);
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = buf,
    };
    spi_device_polling_transmit(s_spi, &t);
}

static void cmd1(uint8_t c)
{
    send(&c, 1, false);
}

static void cmd2(uint8_t c, uint8_t arg)
{
    uint8_t b[2] = {c, arg};
    send(b, 2, false);
}

#if OLED_PINTEST
static void pin_test(void)
{
    const struct { gpio_num_t pin; const char *name; } pins[] = {
        {PIN_OLED_SCLK, "CLK / D0 / SCL"},
        {PIN_OLED_MOSI, "MOSI / D1 / SDA"},
        {PIN_OLED_CS, "CS"},
        {PIN_OLED_DC, "DC"},
        {PIN_OLED_RST, "RES / RST"},
    };
    const int n = sizeof(pins) / sizeof(pins[0]);
    for (int i = 0; i < n; i++) {
        gpio_reset_pin(pins[i].pin);
        gpio_set_direction(pins[i].pin, GPIO_MODE_OUTPUT);
        gpio_set_level(pins[i].pin, 0);
    }
    ESP_LOGW(TAG, "=== PRUEBA DE PINES: mide entre GND y cada patilla de la pantalla ===");
    for (int vuelta = 1; vuelta <= 2; vuelta++) {
        for (int i = 0; i < n; i++) {
            gpio_set_level(pins[i].pin, 1);
            ESP_LOGW(TAG, "[vuelta %d] Ahora SOLO %s (GPIO %d) debe marcar 3,3 V; el resto 0 V",
                     vuelta, pins[i].name, pins[i].pin);
            vTaskDelay(pdMS_TO_TICKS(4000));
            gpio_set_level(pins[i].pin, 0);
        }
    }
    ESP_LOGW(TAG, "=== FIN DE LA PRUEBA DE PINES ===");
    for (int i = 0; i < n; i++) {
        gpio_reset_pin(pins[i].pin);
    }
}
#endif

esp_err_t sh1106_init(void)
{
#if OLED_PINTEST
    pin_test();
#endif
    /* Pines DC y RST como salidas normales */
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_OLED_DC) | (1ULL << PIN_OLED_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&io));

    /* Bus SPI (solo escribimos, no hace falta MISO) */
    spi_bus_config_t bus = {
        .sclk_io_num = PIN_OLED_SCLK,
        .mosi_io_num = PIN_OLED_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 256,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = OLED_SPI_HZ,
        .mode = 0,
        .spics_io_num = PIN_OLED_CS,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &s_spi));

    /* Reset hardware */
    gpio_set_level(PIN_OLED_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_OLED_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    /* Secuencia de arranque típica del SH1106 */
    cmd1(0xAE);        /* pantalla apagada */
    cmd2(0xD5, 0x80);  /* divisor de reloj */
    cmd2(0xA8, 0x3F);  /* multiplex 1/64 */
    cmd2(0xD3, 0x00);  /* sin desplazamiento vertical */
    cmd1(0x40);        /* línea de inicio 0 */
    cmd2(0xAD, 0x8B);  /* convertidor DC-DC activado */
    cmd1(0xA1);        /* remapeo de segmentos (espejo horizontal) */
    cmd1(0xC8);        /* barrido COM invertido (espejo vertical) */
    cmd2(0xDA, 0x12);  /* configuración de pines COM */
    cmd2(0x81, 0xCF);  /* contraste */
    cmd2(0xD9, 0x1F);  /* pre-carga */
    cmd2(0xDB, 0x40);  /* nivel VCOMH */
    cmd1(0x32);        /* tensión de la bomba 8 V */
    cmd2(0x8D, 0x14);  /* bomba de carga del SSD1306: muchos módulos "SH1106" llevan
                          en realidad un SSD1306 y sin esto la pantalla queda negra.
                          El SH1106 la ignora. */
    cmd2(0x20, 0x02);  /* SSD1306: direccionamiento por páginas (en el SH1106 no hace nada) */
    cmd1(0xA4);        /* mostrar contenido de la RAM */
    cmd1(0xA6);        /* modo normal (no invertido) */

    /* Limpia la RAM antes de encender para no ver basura */
    static const uint8_t zeros[132] = {0};
    for (int page = 0; page < 8; page++) {
        uint8_t addr[3] = {(uint8_t)(0xB0 + page), 0x00, 0x10};
        send(addr, 3, false);
        send(zeros, sizeof(zeros), true);
    }

    cmd1(0xAF);        /* pantalla encendida */
#if OLED_SELFTEST
    ESP_LOGW(TAG, "Prueba: pantalla entera en blanco 2 s");
    cmd1(0xA5);        /* todos los píxeles encendidos, ignorando la RAM */
    vTaskDelay(pdMS_TO_TICKS(2000));
    cmd1(0xA4);        /* vuelve a mostrar la RAM */
#endif
    ESP_LOGI(TAG, "OLED inicializada (SCLK=%d MOSI=%d CS=%d DC=%d RST=%d)",
             PIN_OLED_SCLK, PIN_OLED_MOSI, PIN_OLED_CS, PIN_OLED_DC, PIN_OLED_RST);
    return ESP_OK;
}

void sh1106_flush(const uint8_t *fb)
{
    for (int page = 0; page < 8; page++) {
        uint8_t addr[3] = {
            (uint8_t)(0xB0 + page),
            (uint8_t)(0x00 | (SH1106_COL_OFFSET & 0x0F)),
            (uint8_t)(0x10 | (SH1106_COL_OFFSET >> 4)),
        };
        send(addr, 3, false);
        send(&fb[page * SH1106_WIDTH], SH1106_WIDTH, true);
    }
}

void sh1106_set_contrast(uint8_t value)
{
    cmd2(0x81, value);
}

void sh1106_set_flip(bool flipped)
{
    if (flipped) {
        cmd1(0xA0);
        cmd1(0xC0);
    } else {
        cmd1(0xA1);
        cmd1(0xC8);
    }
}

void sh1106_set_power(bool on)
{
    cmd1(on ? 0xAF : 0xAE);
}
