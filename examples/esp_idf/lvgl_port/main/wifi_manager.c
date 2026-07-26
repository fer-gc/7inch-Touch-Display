#include "wifi_manager.h"

#include <stdlib.h>
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "wifi_mgr";

#define NVS_NS "wifi_cfg"
#define NVS_KEY_SSID "ssid"
#define NVS_KEY_PASS "pass"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static EventGroupHandle_t s_wifi_events;
static wifi_mgr_event_cb_t s_cb;
static void *s_cb_user;
static wifi_mgr_state_t s_state = WIFI_MGR_STATE_IDLE;
static int s_retry;
static bool s_initialized;

static void set_state(wifi_mgr_state_t state)
{
    s_state = state;
    if (s_cb) {
        s_cb(state, s_cb_user);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        /* wait for explicit connect */
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry < 5 && s_state == WIFI_MGR_STATE_CONNECTING) {
            s_retry++;
            ESP_LOGW(TAG, "retry connect (%d)", s_retry);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_wifi_events, WIFI_FAIL_BIT);
            set_state(WIFI_MGR_STATE_FAILED);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "got ip: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry = 0;
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
        set_state(WIFI_MGR_STATE_CONNECTED);
    }
}

esp_err_t wifi_manager_init(wifi_mgr_event_cb_t cb, void *user_data)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_cb = cb;
    s_cb_user = user_data;
    s_wifi_events = xEventGroupCreate();
    if (!s_wifi_events) {
        return ESP_ERR_NO_MEM;
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    s_initialized = true;
    return ESP_OK;
}

esp_err_t wifi_manager_start(void)
{
    return esp_wifi_start();
}

bool wifi_manager_has_credentials(void)
{
    char ssid[WIFI_MGR_SSID_LEN] = {0};
    char pass[WIFI_MGR_PASS_LEN] = {0};
    return wifi_manager_load_credentials(ssid, sizeof(ssid), pass, sizeof(pass)) == ESP_OK && ssid[0] != '\0';
}

esp_err_t wifi_manager_load_credentials(char *ssid, size_t ssid_len, char *pass, size_t pass_len)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        return err;
    }

    size_t ssid_sz = ssid_len;
    size_t pass_sz = pass_len;
    err = nvs_get_str(h, NVS_KEY_SSID, ssid, &ssid_sz);
    if (err == ESP_OK) {
        err = nvs_get_str(h, NVS_KEY_PASS, pass, &pass_sz);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            if (pass && pass_len) {
                pass[0] = '\0';
            }
            err = ESP_OK;
        }
    }
    nvs_close(h);
    return err;
}

esp_err_t wifi_manager_save_credentials(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }

    err = nvs_set_str(h, NVS_KEY_SSID, ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(h, NVS_KEY_PASS, pass ? pass : "");
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

esp_err_t wifi_manager_clear_credentials(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }
    nvs_erase_key(h, NVS_KEY_SSID);
    nvs_erase_key(h, NVS_KEY_PASS);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t wifi_manager_connect(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_config_t wifi_config = {0};
    strlcpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid));
    if (pass) {
        strlcpy((char *)wifi_config.sta.password, pass, sizeof(wifi_config.sta.password));
    }
    /* Accept open and secured networks; password empty => open AP */
    wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;

    xEventGroupClearBits(s_wifi_events, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
    s_retry = 0;
    set_state(WIFI_MGR_STATE_CONNECTING);

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        set_state(WIFI_MGR_STATE_FAILED);
    }
    return err;
}

esp_err_t wifi_manager_connect_saved(void)
{
    char ssid[WIFI_MGR_SSID_LEN] = {0};
    char pass[WIFI_MGR_PASS_LEN] = {0};
    esp_err_t err = wifi_manager_load_credentials(ssid, sizeof(ssid), pass, sizeof(pass));
    if (err != ESP_OK) {
        return err;
    }
    return wifi_manager_connect(ssid, pass);
}

esp_err_t wifi_manager_disconnect(void)
{
    set_state(WIFI_MGR_STATE_DISCONNECTED);
    return esp_wifi_disconnect();
}

esp_err_t wifi_manager_scan(wifi_mgr_ap_t *out, uint16_t *count)
{
    if (!out || !count || *count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active.min = 100,
        .scan_time.active.max = 300,
    };

    esp_err_t err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        return err;
    }

    uint16_t ap_num = 0;
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_num));
    if (ap_num == 0) {
        *count = 0;
        return ESP_OK;
    }

    wifi_ap_record_t *records = calloc(ap_num, sizeof(wifi_ap_record_t));
    if (!records) {
        return ESP_ERR_NO_MEM;
    }

    err = esp_wifi_scan_get_ap_records(&ap_num, records);
    if (err != ESP_OK) {
        free(records);
        return err;
    }

    uint16_t max = *count;
    uint16_t n = 0;
    for (uint16_t i = 0; i < ap_num && n < max; i++) {
        if (records[i].ssid[0] == '\0') {
            continue;
        }
        /* skip duplicate SSIDs, keep strongest */
        bool dup = false;
        for (uint16_t j = 0; j < n; j++) {
            if (strcmp(out[j].ssid, (const char *)records[i].ssid) == 0) {
                if (records[i].rssi > out[j].rssi) {
                    out[j].rssi = records[i].rssi;
                    out[j].authmode = records[i].authmode;
                }
                dup = true;
                break;
            }
        }
        if (dup) {
            continue;
        }
        strlcpy(out[n].ssid, (const char *)records[i].ssid, WIFI_MGR_SSID_LEN);
        out[n].rssi = records[i].rssi;
        out[n].authmode = records[i].authmode;
        n++;
    }

    free(records);
    *count = n;
    return ESP_OK;
}

bool wifi_manager_is_connected(void)
{
    return s_state == WIFI_MGR_STATE_CONNECTED;
}

wifi_mgr_state_t wifi_manager_get_state(void)
{
    return s_state;
}

esp_err_t wifi_manager_wait_connected(uint32_t timeout_ms)
{
    EventBits_t bits = xEventGroupWaitBits(
        s_wifi_events,
        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
        pdFALSE,
        pdFALSE,
        pdMS_TO_TICKS(timeout_ms));

    if (bits & WIFI_CONNECTED_BIT) {
        return ESP_OK;
    }
    return ESP_ERR_TIMEOUT;
}
