#include "ui_wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui_common.h"
#include "wifi_manager.h"

static const char *TAG = "ui_wifi";

static lv_obj_t *s_screen;
static lv_obj_t *s_list;
static lv_obj_t *s_status;
static lv_obj_t *s_spinner;
static lv_obj_t *s_pass_panel;
static lv_obj_t *s_ta_pass;
static lv_obj_t *s_kb;
static lv_obj_t *s_lbl_ssid;

static char s_selected_ssid[WIFI_MGR_SSID_LEN];
static ui_wifi_connected_cb_t s_on_connected;
static bool s_scanning;

static void set_busy(bool busy)
{
    if (s_spinner) {
        if (busy) {
            lv_obj_clear_flag(s_spinner, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_spinner, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void ui_wifi_set_status(const char *text)
{
    if (!s_status || !text) {
        return;
    }
    lv_label_set_text(s_status, text);
}

static void hide_pass_panel(void)
{
    if (s_kb) {
        lv_keyboard_set_textarea(s_kb, NULL);
        lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_pass_panel) {
        lv_obj_add_flag(s_pass_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_pass_panel(const char *ssid, bool need_pass)
{
    strlcpy(s_selected_ssid, ssid, sizeof(s_selected_ssid));
    if (s_lbl_ssid) {
        lv_label_set_text_fmt(s_lbl_ssid, "Red: %s", ssid);
    }
    if (s_ta_pass) {
        lv_textarea_set_text(s_ta_pass, "");
        if (need_pass) {
            lv_obj_clear_flag(s_ta_pass, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
            lv_keyboard_set_textarea(s_kb, s_ta_pass);
            lv_obj_add_state(s_ta_pass, LV_STATE_FOCUSED);
        } else {
            lv_obj_add_flag(s_ta_pass, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
        }
    }
    lv_obj_clear_flag(s_pass_panel, LV_OBJ_FLAG_HIDDEN);
}

static void fill_list(const wifi_mgr_ap_t *aps, uint16_t count);

static void scan_task(void *arg)
{
    (void)arg;
    wifi_mgr_ap_t aps[WIFI_MGR_MAX_AP];
    uint16_t count = WIFI_MGR_MAX_AP;

    lvgl_port_lock(0);
    ui_wifi_set_status("Buscando redes...");
    set_busy(true);
    lvgl_port_unlock();

    esp_err_t err = wifi_manager_scan(aps, &count);

    lvgl_port_lock(0);
    set_busy(false);
    s_scanning = false;
    if (err != ESP_OK) {
        ui_wifi_set_status("Error al escanear");
        ESP_LOGE(TAG, "scan failed: %s", esp_err_to_name(err));
    } else if (count == 0) {
        ui_wifi_set_status("No se encontraron redes");
        fill_list(NULL, 0);
    } else {
        char msg[48];
        snprintf(msg, sizeof(msg), "%u redes encontradas", (unsigned)count);
        ui_wifi_set_status(msg);
        fill_list(aps, count);
    }
    lvgl_port_unlock();

    vTaskDelete(NULL);
}

static void start_scan(void)
{
    if (s_scanning) {
        return;
    }
    s_scanning = true;
    xTaskCreatePinnedToCore(scan_task, "wifi_scan", 4096, NULL, 4, NULL, 0);
}

typedef struct {
    char ssid[WIFI_MGR_SSID_LEN];
    char pass[WIFI_MGR_PASS_LEN];
} connect_args_t;

static void connect_task(void *arg)
{
    connect_args_t *a = (connect_args_t *)arg;

    lvgl_port_lock(0);
    ui_wifi_set_status("Conectando...");
    set_busy(true);
    hide_pass_panel();
    lvgl_port_unlock();

    esp_err_t err = wifi_manager_connect(a->ssid, a->pass);
    if (err == ESP_OK) {
        err = wifi_manager_wait_connected(20000);
    }

    lvgl_port_lock(0);
    set_busy(false);
    if (err == ESP_OK) {
        wifi_manager_save_credentials(a->ssid, a->pass);
        ui_wifi_set_status("Conectado");
        if (s_on_connected) {
            s_on_connected();
        }
    } else {
        ui_wifi_set_status("No se pudo conectar");
    }
    lvgl_port_unlock();

    free(a);
    vTaskDelete(NULL);
}

static void on_ap_clicked(lv_event_t *e)
{
    wifi_mgr_ap_t *ap = (wifi_mgr_ap_t *)lv_event_get_user_data(e);
    if (!ap) {
        return;
    }
    bool need_pass = ap->authmode != WIFI_AUTH_OPEN;
    show_pass_panel(ap->ssid, need_pass);
    if (!need_pass) {
        connect_args_t *args = calloc(1, sizeof(connect_args_t));
        if (!args) {
            return;
        }
        strlcpy(args->ssid, ap->ssid, sizeof(args->ssid));
        xTaskCreatePinnedToCore(connect_task, "wifi_conn", 4096, args, 4, NULL, 0);
    }
}

static void fill_list(const wifi_mgr_ap_t *aps, uint16_t count)
{
    if (!s_list) {
        return;
    }
    lv_obj_clean(s_list);

    static wifi_mgr_ap_t s_aps[WIFI_MGR_MAX_AP];
    uint16_t n = count > WIFI_MGR_MAX_AP ? WIFI_MGR_MAX_AP : count;
    if (aps && n) {
        memcpy(s_aps, aps, n * sizeof(wifi_mgr_ap_t));
    }

    for (uint16_t i = 0; i < n; i++) {
        char label[96];
        const char *lock = s_aps[i].authmode == WIFI_AUTH_OPEN ? "" : " *";
        snprintf(label, sizeof(label), "%.32s%s  (%d dBm)", s_aps[i].ssid, lock, (int)s_aps[i].rssi);
        lv_obj_t *btn = lv_list_add_button(s_list, LV_SYMBOL_WIFI, label);
        lv_obj_add_event_cb(btn, on_ap_clicked, LV_EVENT_CLICKED, &s_aps[i]);
    }
}

static void on_scan_clicked(lv_event_t *e)
{
    (void)e;
    start_scan();
}

static void on_connect_clicked(lv_event_t *e)
{
    (void)e;
    connect_args_t *args = calloc(1, sizeof(connect_args_t));
    if (!args) {
        return;
    }
    strlcpy(args->ssid, s_selected_ssid, sizeof(args->ssid));
    if (s_ta_pass) {
        strlcpy(args->pass, lv_textarea_get_text(s_ta_pass), sizeof(args->pass));
    }
    xTaskCreatePinnedToCore(connect_task, "wifi_conn", 4096, args, 4, NULL, 0);
}

static void on_cancel_clicked(lv_event_t *e)
{
    (void)e;
    hide_pass_panel();
}

void ui_wifi_create(ui_wifi_connected_cb_t on_connected)
{
    s_on_connected = on_connected;

    s_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(0x1A1A2E), 0);

    lv_obj_t *title = lv_label_create(s_screen);
    lv_label_set_text(title, "Conectar WiFi");
    lv_obj_set_style_text_color(title, lv_color_hex(0xEAEAEA), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    s_status = lv_label_create(s_screen);
    lv_label_set_text(s_status, "Toca Escanear para buscar redes");
    lv_obj_set_style_text_color(s_status, lv_color_hex(0xA0A0B0), 0);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 44);

    lv_obj_t *btn_scan = lv_button_create(s_screen);
    lv_obj_set_size(btn_scan, 140, 40);
    lv_obj_align(btn_scan, LV_ALIGN_TOP_RIGHT, -16, 12);
    lv_obj_add_event_cb(btn_scan, on_scan_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_scan = lv_label_create(btn_scan);
    lv_label_set_text(lbl_scan, LV_SYMBOL_REFRESH " Escanear");
    lv_obj_center(lbl_scan);

    s_list = lv_list_create(s_screen);
    lv_obj_set_size(s_list, 700, 360);
    lv_obj_align(s_list, LV_ALIGN_BOTTOM_LEFT, 16, -16);
    lv_obj_set_style_bg_color(s_list, lv_color_hex(0x16213E), 0);
    lv_obj_set_style_border_width(s_list, 0, 0);

    s_spinner = lv_spinner_create(s_screen);
    lv_obj_set_size(s_spinner, 48, 48);
    lv_obj_align(s_spinner, LV_ALIGN_CENTER, 0, -20);
    lv_obj_add_flag(s_spinner, LV_OBJ_FLAG_HIDDEN);

    s_pass_panel = lv_obj_create(s_screen);
    lv_obj_set_size(s_pass_panel, 520, 200);
    lv_obj_align(s_pass_panel, LV_ALIGN_CENTER, 0, -40);
    lv_obj_set_style_bg_color(s_pass_panel, lv_color_hex(0x0F3460), 0);
    lv_obj_set_style_bg_opa(s_pass_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_pass_panel, 12, 0);
    lv_obj_add_flag(s_pass_panel, LV_OBJ_FLAG_HIDDEN);

    s_lbl_ssid = lv_label_create(s_pass_panel);
    lv_label_set_text(s_lbl_ssid, "Red:");
    lv_obj_set_style_text_color(s_lbl_ssid, lv_color_white(), 0);
    lv_obj_align(s_lbl_ssid, LV_ALIGN_TOP_LEFT, 8, 8);

    s_ta_pass = lv_textarea_create(s_pass_panel);
    lv_obj_set_size(s_ta_pass, 460, 44);
    lv_obj_align(s_ta_pass, LV_ALIGN_TOP_MID, 0, 40);
    lv_textarea_set_one_line(s_ta_pass, true);
    lv_textarea_set_password_mode(s_ta_pass, true);
    lv_textarea_set_placeholder_text(s_ta_pass, "Contrasena");
    lv_textarea_set_max_length(s_ta_pass, 63);

    lv_obj_t *btn_ok = lv_button_create(s_pass_panel);
    lv_obj_set_size(btn_ok, 140, 40);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_LEFT, 20, -12);
    lv_obj_add_event_cb(btn_ok, on_connect_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_ok = lv_label_create(btn_ok);
    lv_label_set_text(lbl_ok, "Conectar");
    lv_obj_center(lbl_ok);

    lv_obj_t *btn_cancel = lv_button_create(s_pass_panel);
    lv_obj_set_size(btn_cancel, 140, 40);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_RIGHT, -20, -12);
    lv_obj_set_style_bg_color(btn_cancel, lv_color_hex(0x555555), 0);
    lv_obj_add_event_cb(btn_cancel, on_cancel_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_cancel = lv_label_create(btn_cancel);
    lv_label_set_text(lbl_cancel, "Cancelar");
    lv_obj_center(lbl_cancel);

    s_kb = lv_keyboard_create(s_screen);
    lv_obj_set_size(s_kb, LV_PCT(100), 180);
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);

    ui_add_brightness_slider(s_screen);
}

void ui_wifi_show(void)
{
    if (s_screen) {
        lv_screen_load(s_screen);
        start_scan();
    }
}

lv_obj_t *ui_wifi_get_screen(void)
{
    return s_screen;
}
