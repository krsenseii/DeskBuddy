#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* ============================================================================
 * Desk Buddy - ESP-IDF 6.1 / ESP32-C3 Super Mini
 * OLED: 1.3 in, 128x64, SH1106, 4-wire SPI
 * Touch: TTP223, digital output active HIGH (default module configuration)
 *
 * Wiring used by this project (GPIO numbers, not physical pin positions):
 *   OLED GND  -> GND
 *   OLED VCC  -> 3V3
 *   OLED CLK  -> GPIO4
 *   OLED MOSI -> GPIO6
 *   OLED CS   -> GPIO7
 *   OLED DC   -> GPIO3
 *   OLED RES  -> GPIO1
 *   TTP VCC   -> 3V3
 *   TTP GND   -> GND
 *   TTP OUT   -> GPIO10
 *
 * If your TTP223 board is configured active LOW, set TOUCH_ACTIVE_LEVEL to 0.
 * ========================================================================== */

static const char *TAG = "DESK_BUDDY";

#define OLED_WIDTH              128
#define OLED_HEIGHT             64
#define OLED_PAGES              (OLED_HEIGHT / 8)
#define OLED_X_OFFSET           2   // Common SH1106 128px module RAM offset; set 0 if shifted.

#define OLED_GPIO_SCK           GPIO_NUM_4
#define OLED_GPIO_MOSI          GPIO_NUM_6
#define OLED_GPIO_CS            GPIO_NUM_7
#define OLED_GPIO_DC            GPIO_NUM_3
#define OLED_GPIO_RST           GPIO_NUM_1

#define TOUCH_GPIO              GPIO_NUM_10
#define TOUCH_ACTIVE_LEVEL      1

#define OLED_SPI_HOST           SPI2_HOST
#define OLED_SPI_CLOCK_HZ       (4 * 1000 * 1000)

static spi_device_handle_t s_oled_spi;
static DMA_ATTR uint8_t s_framebuffer[OLED_WIDTH * OLED_PAGES];

/* ---------- SH1106 low-level SPI ---------- */

static esp_err_t oled_write_command(uint8_t command)
{
    spi_transaction_t transaction = {0};
    transaction.length = 8;
    transaction.flags = SPI_TRANS_USE_TXDATA;
    transaction.tx_data[0] = command;

    ESP_RETURN_ON_ERROR(gpio_set_level(OLED_GPIO_DC, 0), TAG, "Set OLED DC low");
    return spi_device_polling_transmit(s_oled_spi, &transaction);
}

static esp_err_t oled_write_data(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_transaction_t transaction = {0};
    transaction.length = length * 8;
    transaction.tx_buffer = data;

    ESP_RETURN_ON_ERROR(gpio_set_level(OLED_GPIO_DC, 1), TAG, "Set OLED DC high");
    return spi_device_polling_transmit(s_oled_spi, &transaction);
}

static esp_err_t oled_init(void)
{
    gpio_config_t control_gpio = {
        .pin_bit_mask = (1ULL << OLED_GPIO_DC) | (1ULL << OLED_GPIO_RST),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&control_gpio), TAG, "Configure OLED control GPIOs");
    ESP_RETURN_ON_ERROR(gpio_set_level(OLED_GPIO_DC, 0), TAG, "Set DC low");
    ESP_RETURN_ON_ERROR(gpio_set_level(OLED_GPIO_RST, 1), TAG, "Set reset high");

    spi_bus_config_t bus_config = {
        .mosi_io_num = OLED_GPIO_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = OLED_GPIO_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = OLED_WIDTH,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(OLED_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO),
                        TAG, "Initialize SPI bus");

    spi_device_interface_config_t device_config = {
        .clock_speed_hz = OLED_SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = OLED_GPIO_CS,
        .queue_size = 1,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(OLED_SPI_HOST, &device_config, &s_oled_spi),
                        TAG, "Add OLED SPI device");

    /* Hardware reset */
    ESP_RETURN_ON_ERROR(gpio_set_level(OLED_GPIO_RST, 0), TAG, "OLED reset low");
    esp_rom_delay_us(20000);
    ESP_RETURN_ON_ERROR(gpio_set_level(OLED_GPIO_RST, 1), TAG, "OLED reset high");
    vTaskDelay(pdMS_TO_TICKS(20));

    /* SH1106 initialization sequence for 128x64, internal DC/DC enabled. */
    const uint8_t init_commands[] = {
        0xAE,       // Display OFF
        0xD5, 0x80, // Display clock divide / oscillator
        0xA8, 0x3F, // Multiplex ratio: 1/64
        0xD3, 0x00, // Display offset
        0x40,       // Start line = 0
        0xAD, 0x8B, // SH1106 DC-DC control: ON
        0xA1,       // Segment remap
        0xC8,       // COM scan direction remapped
        0xDA, 0x12, // COM pins configuration
        0x81, 0xCF, // Contrast
        0xD9, 0xF1, // Pre-charge period
        0xDB, 0x40, // VCOM deselect level
        0xA4,       // Resume display from RAM
        0xA6,       // Normal display (not inverted)
        0xAF        // Display ON
    };

    for (size_t i = 0; i < sizeof(init_commands); ++i) {
        ESP_RETURN_ON_ERROR(oled_write_command(init_commands[i]), TAG, "SH1106 init command");
    }

    memset(s_framebuffer, 0, sizeof(s_framebuffer));
    return ESP_OK;
}

/* ---------- 128x64 framebuffer drawing (1 bit per pixel) ---------- */

static void fb_clear(uint8_t color)
{
    memset(s_framebuffer, color ? 0xFF : 0x00, sizeof(s_framebuffer));
}

static void fb_pixel(int x, int y, uint8_t color)
{
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return;
    }

    const size_t index = (size_t)(y / 8) * OLED_WIDTH + (size_t)x;
    const uint8_t mask = (uint8_t)(1U << (y & 7));
    if (color) {
        s_framebuffer[index] |= mask;
    } else {
        s_framebuffer[index] &= (uint8_t)~mask;
    }
}

static void fb_fill_round_rect(int x, int y, int width, int height, int radius, uint8_t color)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    if (radius < 0) radius = 0;
    if (radius > width / 2) radius = width / 2;
    if (radius > height / 2) radius = height / 2;

    const int r2 = radius * radius;
    for (int py = y; py < y + height; ++py) {
        for (int px = x; px < x + width; ++px) {
            int nearest_x = px;
            int nearest_y = py;
            if (px < x + radius) nearest_x = x + radius;
            else if (px >= x + width - radius) nearest_x = x + width - radius - 1;
            if (py < y + radius) nearest_y = y + radius;
            else if (py >= y + height - radius) nearest_y = y + height - radius - 1;

            const int dx = px - nearest_x;
            const int dy = py - nearest_y;
            if ((dx * dx + dy * dy) <= r2) {
                fb_pixel(px, py, color);
            }
        }
    }
}

static void fb_line(int x0, int y0, int x1, int y1, uint8_t color, int thickness)
{
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int error = dx + dy;
    const int radius = thickness / 2;

    while (true) {
        for (int oy = -radius; oy <= radius; ++oy) {
            for (int ox = -radius; ox <= radius; ++ox) {
                fb_pixel(x0 + ox, y0 + oy, color);
            }
        }
        if (x0 == x1 && y0 == y1) break;
        const int twice_error = 2 * error;
        if (twice_error >= dy) { error += dy; x0 += sx; }
        if (twice_error <= dx) { error += dx; y0 += sy; }
    }
}

static void fb_draw_normal_eye(int x, bool left_eye)
{
    /* White outer eye, black inset, white rectangular pupil. */
    fb_fill_round_rect(x, 10, 40, 44, 8, 1);
    fb_fill_round_rect(x + 6, 16, 28, 32, 5, 0);

    const int pupil_x = left_eye ? x + 22 : x + 11;
    fb_fill_round_rect(pupil_x, 24, 6, 17, 2, 1);
    fb_pixel(pupil_x + 1, 27, 0); // tiny dark pixel highlight detail
}

static void fb_draw_surprised_eye(int x)
{
    fb_fill_round_rect(x, 6, 40, 52, 9, 1);
    fb_fill_round_rect(x + 6, 12, 28, 40, 5, 0);
    fb_fill_round_rect(x + 15, 21, 10, 22, 3, 1);
    fb_pixel(x + 17, 24, 0);
}

static void fb_draw_blink(void)
{
    fb_fill_round_rect(22, 29, 31, 5, 2, 1);
    fb_fill_round_rect(75, 29, 31, 5, 2, 1);
    fb_line(18, 31, 22, 28, 1, 3);
    fb_line(53, 28, 57, 31, 1, 3);
    fb_line(71, 31, 75, 28, 1, 3);
    fb_line(106, 28, 110, 31, 1, 3);
}

static esp_err_t oled_flush(void)
{
    for (uint8_t page = 0; page < OLED_PAGES; ++page) {
        const uint8_t column = OLED_X_OFFSET;
        ESP_RETURN_ON_ERROR(oled_write_command((uint8_t)(0xB0 | page)), TAG, "Set OLED page");
        ESP_RETURN_ON_ERROR(oled_write_command((uint8_t)(0x00 | (column & 0x0F))), TAG, "Set OLED low column");
        ESP_RETURN_ON_ERROR(oled_write_command((uint8_t)(0x10 | ((column >> 4) & 0x0F))), TAG, "Set OLED high column");
        ESP_RETURN_ON_ERROR(oled_write_data(&s_framebuffer[page * OLED_WIDTH], OLED_WIDTH),
                            TAG, "Send OLED page");
    }
    return ESP_OK;
}

static void draw_face(bool touched, bool blinking)
{
    fb_clear(0);

    if (blinking && !touched) {
        fb_draw_blink();
    } else if (touched) {
        fb_draw_surprised_eye(17);
        fb_draw_surprised_eye(71);
    } else {
        fb_draw_normal_eye(17, true);
        fb_draw_normal_eye(71, false);
    }
}

/* ---------- TTP223 ---------- */

static esp_err_t touch_init(void)
{
    gpio_config_t touch_config = {
        .pin_bit_mask = 1ULL << TOUCH_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&touch_config);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting Desk Buddy - ESP-IDF 6.1 / ESP32-C3");
    ESP_ERROR_CHECK(oled_init());
    ESP_ERROR_CHECK(touch_init());

    ESP_LOGI(TAG, "SH1106 ready. TTP223 on GPIO%d", TOUCH_GPIO);
    ESP_LOGI(TAG, "Touch the TTP223 to make the eyes surprised.");

    bool previous_touch = false;
    int64_t last_blink_start_ms = 0;
    bool blink_active = false;

    while (true) {
        const int64_t now_ms = esp_timer_get_time() / 1000;
        const int raw_touch = gpio_get_level(TOUCH_GPIO);
        const bool touched = (raw_touch == TOUCH_ACTIVE_LEVEL);

        if (touched != previous_touch) {
            ESP_LOGI(TAG, "Touch %s", touched ? "detected" : "released");
            previous_touch = touched;
        }

        /* Short blink every ~3.8 seconds. The display stays surprised while touched. */
        const int64_t cycle_ms = now_ms % 3800;
        blink_active = (cycle_ms < 150);

        draw_face(touched, blink_active);
        ESP_ERROR_CHECK(oled_flush());

        vTaskDelay(pdMS_TO_TICKS(35));
    }
}
