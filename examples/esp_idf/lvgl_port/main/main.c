// VIEWE — App clima (Open-Meteo)
// https://www.display-wiki.com/smartdisplay/esp32_5_800_480
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "nvs_flash.h"
#include "ui_app.h"

static const char *TAG = "weather_app";

static esp_err_t init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

static esp_err_t init_spiffs(void)
{
    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/spiffs",
        .partition_label = "storage",
        .max_files = 8,
        .format_if_mount_failed = true,
    };

    esp_err_t err = esp_vfs_spiffs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS mount failed: %s", esp_err_to_name(err));
        return err;
    }

    size_t total = 0;
    size_t used = 0;
    if (esp_spiffs_info("storage", &total, &used) == ESP_OK) {
        ESP_LOGI(TAG, "SPIFFS: used %u / %u bytes", (unsigned)used, (unsigned)total);
    }
    return ESP_OK;
}

void app_main(void)
{
    ESP_ERROR_CHECK(init_nvs());
    ESP_ERROR_CHECK(init_spiffs());

    ESP_LOGI(TAG, "Starting LCD HW initialization...");
    ESP_ERROR_CHECK(app_lcd_init());

#if VIEWE_7_TP
    ESP_LOGI(TAG, "Starting Touch initialization...");
    ESP_ERROR_CHECK(app_touch_init());
#endif

    ESP_LOGI(TAG, "Starting LVGL initialization...");
    ESP_ERROR_CHECK(app_lvgl_init());

    ESP_LOGI(TAG, "Starting weather UI...");
    ESP_ERROR_CHECK(ui_app_start());
}
