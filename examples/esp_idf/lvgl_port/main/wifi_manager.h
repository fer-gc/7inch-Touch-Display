#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_wifi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WIFI_MGR_MAX_AP 20
#define WIFI_MGR_SSID_LEN 33
#define WIFI_MGR_PASS_LEN 65

typedef struct {
    char ssid[WIFI_MGR_SSID_LEN];
    int8_t rssi;
    wifi_auth_mode_t authmode;
} wifi_mgr_ap_t;

typedef enum {
    WIFI_MGR_STATE_IDLE = 0,
    WIFI_MGR_STATE_CONNECTING,
    WIFI_MGR_STATE_CONNECTED,
    WIFI_MGR_STATE_DISCONNECTED,
    WIFI_MGR_STATE_FAILED,
} wifi_mgr_state_t;

typedef void (*wifi_mgr_event_cb_t)(wifi_mgr_state_t state, void *user_data);

esp_err_t wifi_manager_init(wifi_mgr_event_cb_t cb, void *user_data);
esp_err_t wifi_manager_start(void);

bool wifi_manager_has_credentials(void);
esp_err_t wifi_manager_load_credentials(char *ssid, size_t ssid_len, char *pass, size_t pass_len);
esp_err_t wifi_manager_save_credentials(const char *ssid, const char *pass);
esp_err_t wifi_manager_clear_credentials(void);

esp_err_t wifi_manager_connect(const char *ssid, const char *pass);
esp_err_t wifi_manager_connect_saved(void);
esp_err_t wifi_manager_disconnect(void);

esp_err_t wifi_manager_scan(wifi_mgr_ap_t *out, uint16_t *count);
bool wifi_manager_is_connected(void);
wifi_mgr_state_t wifi_manager_get_state(void);
esp_err_t wifi_manager_wait_connected(uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif
