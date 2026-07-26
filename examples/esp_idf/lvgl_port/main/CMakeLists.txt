idf_component_register(
    SRCS "main.c" "board.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_lcd
        esp_driver_gpio
        esp_driver_i2c
        espressif__esp_lvgl_port
        lvgl
        espressif__esp_lcd_touch_gt911
)
