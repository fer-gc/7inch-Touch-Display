idf_component_register(
    SRCS
        "main.c"
        "board.c"
        "backlight.c"
        "wifi_manager.c"
        "weather_client.c"
        "ui_common.c"
        "ui_stats.c"
        "ui_wifi.c"
        "ui_weather.c"
        "ui_app.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_lcd
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        espressif__esp_lvgl_port
        lvgl
        espressif__esp_lcd_touch_gt911
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_http_client
        spiffs
        mbedtls
)

spiffs_create_partition_image(storage ${CMAKE_CURRENT_LIST_DIR}/assets FLASH_IN_PROJECT)
