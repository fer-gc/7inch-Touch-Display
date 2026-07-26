#include "ui_app.h"

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui_stats.h"
#include "ui_weather.h"
#include "ui_wifi.h"
#include "wifi_manager.h"

static const char *TAG = "ui_app";

static void go_weather(void)
{
    lvgl_port_lock(0);
    ui_weather_show();
    lvgl_port_unlock();
}

static void go_wifi(void)
{
    lvgl_port_lock(0);
    ui_wifi_show();
    lvgl_port_unlock();
}

static void on_wifi_connected(void)
{
    go_weather();
}

static void on_weather_wifi(void)
{
    go_wifi();
}

static void wifi_event_cb(wifi_mgr_state_t state, void *user_data)
{
    (void)user_data;
    if (state == WIFI_MGR_STATE_CONNECTED) {
        ESP_LOGI(TAG, "WiFi connected");
    } else if (state == WIFI_MGR_STATE_FAILED) {
        ESP_LOGW(TAG, "WiFi connection failed");
    }
}

static void boot_task(void *arg)
{
    (void)arg;

    bool show_weather = false;
    if (wifi_manager_has_credentials()) {
        ESP_LOGI(TAG, "Trying saved WiFi credentials");
        if (wifi_manager_connect_saved() == ESP_OK &&
            wifi_manager_wait_connected(15000) == ESP_OK) {
            show_weather = true;
        }
    }

    if (show_weather) {
        go_weather();
    } else {
        go_wifi();
    }

    vTaskDelete(NULL);
}

esp_err_t ui_app_start(void)
{
    ESP_ERROR_CHECK(wifi_manager_init(wifi_event_cb, NULL));
    ESP_ERROR_CHECK(wifi_manager_start());

    lvgl_port_lock(0);
    ui_wifi_create(on_wifi_connected);
    ui_weather_create(on_weather_wifi);
    lvgl_port_unlock();

    ESP_ERROR_CHECK(ui_stats_start());

    xTaskCreatePinnedToCore(boot_task, "app_boot", 4096, NULL, 5, NULL, 0);
    return ESP_OK;
}
