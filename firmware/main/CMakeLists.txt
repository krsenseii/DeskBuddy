idf_component_register(
    SRCS
        "main.c" "ui.c" "screens.c"
        "sh1106.c" "gfx.c" "font5x7.c" "eyes.c"
        "storage.c" "settings.c" "clock_mgr.c" "touch.c"
        "pomodoro.c" "tasks.c" "weather.c" "weather_icons.c"
        "wifi_mgr.c" "dns_server.c" "portal.c" "api.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_spi esp_driver_gpio esp_timer nvs_flash
        esp_wifi esp_netif esp_event esp_http_server esp_http_client
        mbedtls lwip
    EMBED_TXTFILES "portal.html"
)
