#include "ui_weather.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui_common.h"

/* picolibc/nano printf has no %f — format floats with integers */
static void fmt_one_decimal(char *buf, size_t n, float v)
{
    int neg = v < 0.0f;
    if (neg) {
        v = -v;
    }
    int whole = (int)v;
    int frac = (int)((v - (float)whole) * 10.0f + 0.5f);
    if (frac >= 10) {
        frac = 0;
        whole++;
    }
    snprintf(buf, n, "%s%d.%d", neg ? "-" : "", whole, frac);
}

static const char *TAG = "ui_weather";

static lv_obj_t *s_screen;
static lv_obj_t *s_bg;
static lv_obj_t *s_panel;
static lv_obj_t *s_ta_city;
static lv_obj_t *s_kb;
static lv_obj_t *s_lbl_city;
static lv_obj_t *s_lbl_temp;
static lv_obj_t *s_lbl_desc;
static lv_obj_t *s_lbl_details;
static lv_obj_t *s_status;
static lv_obj_t *s_spinner;

static ui_weather_wifi_cb_t s_on_wifi;
static bool s_fetching;

static void set_busy(bool busy)
{
    if (!s_spinner) {
        return;
    }
    if (busy) {
        lv_obj_clear_flag(s_spinner, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_spinner, LV_OBJ_FLAG_HIDDEN);
    }
}

void ui_weather_set_status(const char *text)
{
    if (s_status && text) {
        lv_label_set_text(s_status, text);
    }
}

void ui_weather_apply(const weather_info_t *info)
{
    if (!info) {
        return;
    }

    lv_obj_set_style_bg_color(s_screen, lv_color_hex(weather_category_color(info->category)), 0);

    const char *path = weather_category_bg_path(info->category);
    if (s_bg) {
        lv_image_set_src(s_bg, path);
        lv_obj_set_size(s_bg, LV_PCT(100), LV_PCT(100));
        lv_image_set_inner_align(s_bg, LV_IMAGE_ALIGN_STRETCH);
    }

    if (info->country[0]) {
        lv_label_set_text_fmt(s_lbl_city, "%s, %s", info->city, info->country);
    } else {
        lv_label_set_text(s_lbl_city, info->city);
    }

    char temp_s[24];
    char wind_s[24];
    char details[96];
    fmt_one_decimal(temp_s, sizeof(temp_s), info->temperature_c);
    fmt_one_decimal(wind_s, sizeof(wind_s), info->wind_kmh);
    lv_label_set_text_fmt(s_lbl_temp, "%s °C", temp_s);
    lv_label_set_text(s_lbl_desc, info->description);
    snprintf(details, sizeof(details), "Humedad: %d%%   Viento: %s km/h",
             (int)(info->humidity + 0.5f), wind_s);
    lv_label_set_text(s_lbl_details, details);
    ui_weather_set_status("Listo");
}

static void fetch_task(void *arg)
{
    char *city = (char *)arg;
    weather_info_t info;

    lvgl_port_lock(0);
    ui_weather_set_status("Buscando clima...");
    set_busy(true);
    lvgl_port_unlock();

    esp_err_t err = weather_fetch_by_city(city, &info);

    lvgl_port_lock(0);
    set_busy(false);
    s_fetching = false;
    if (err == ESP_OK) {
        ui_weather_apply(&info);
        ESP_LOGI(TAG, "%s: %dC code=%d", info.city, (int)info.temperature_c, info.weather_code);
    } else if (err == ESP_ERR_NOT_FOUND) {
        ui_weather_set_status("Ciudad no encontrada");
    } else {
        ui_weather_set_status("Error al obtener el clima");
        ESP_LOGE(TAG, "fetch failed: %s", esp_err_to_name(err));
    }
    lvgl_port_unlock();

    free(city);
    vTaskDelete(NULL);
}

static void start_fetch(const char *city)
{
    if (s_fetching || !city || !city[0]) {
        return;
    }
    size_t n = strlen(city) + 1;
    char *copy = malloc(n);
    if (!copy) {
        return;
    }
    memcpy(copy, city, n);
    s_fetching = true;
    xTaskCreatePinnedToCore(fetch_task, "wx_fetch", 12288, copy, 4, NULL, 0);
}

static void on_search_clicked(lv_event_t *e)
{
    (void)e;
    const char *city = lv_textarea_get_text(s_ta_city);
    if (s_kb) {
        lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
        lv_keyboard_set_textarea(s_kb, NULL);
    }
    start_fetch(city);
}

static void on_ta_clicked(lv_event_t *e)
{
    (void)e;
    if (s_kb) {
        lv_keyboard_set_textarea(s_kb, s_ta_city);
        lv_obj_clear_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
    }
}

static void on_kb_ready(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
        lv_keyboard_set_textarea(s_kb, NULL);
        if (code == LV_EVENT_READY) {
            on_search_clicked(NULL);
        }
    }
}

static void on_wifi_clicked(lv_event_t *e)
{
    (void)e;
    if (s_on_wifi) {
        s_on_wifi();
    }
}

void ui_weather_create(ui_weather_wifi_cb_t on_wifi)
{
    s_on_wifi = on_wifi;

    s_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(0x2C3E50), 0);
    lv_obj_clear_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);

    s_bg = lv_image_create(s_screen);
    lv_obj_set_size(s_bg, LV_PCT(100), LV_PCT(100));
    lv_obj_align(s_bg, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(s_bg, LV_OBJ_FLAG_IGNORE_LAYOUT);

    s_panel = lv_obj_create(s_screen);
    lv_obj_set_size(s_panel, 680, 360);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, -24, -10);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_panel, 0, 0);
    lv_obj_set_style_radius(s_panel, 16, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_wifi = lv_button_create(s_screen);
    lv_obj_set_size(btn_wifi, 100, 36);
    lv_obj_align(btn_wifi, LV_ALIGN_TOP_LEFT, 12, 12);
    lv_obj_set_style_bg_opa(btn_wifi, LV_OPA_70, 0);
    lv_obj_add_event_cb(btn_wifi, on_wifi_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_wifi = lv_label_create(btn_wifi);
    lv_label_set_text(lbl_wifi, LV_SYMBOL_WIFI " WiFi");
    lv_obj_center(lbl_wifi);

    s_ta_city = lv_textarea_create(s_panel);
    lv_obj_set_size(s_ta_city, 480, 44);
    lv_obj_align(s_ta_city, LV_ALIGN_TOP_LEFT, 12, 12);
    lv_textarea_set_one_line(s_ta_city, true);
    lv_textarea_set_placeholder_text(s_ta_city, "Ciudad (ej. Madrid)");
    lv_textarea_set_max_length(s_ta_city, 48);
    lv_obj_add_event_cb(s_ta_city, on_ta_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btn_search = lv_button_create(s_panel);
    lv_obj_set_size(btn_search, 140, 44);
    lv_obj_align(btn_search, LV_ALIGN_TOP_RIGHT, -12, 12);
    lv_obj_add_event_cb(btn_search, on_search_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_search = lv_label_create(btn_search);
    lv_label_set_text(lbl_search, LV_SYMBOL_OK " Buscar");
    lv_obj_center(lbl_search);

    s_lbl_city = lv_label_create(s_panel);
    lv_label_set_text(s_lbl_city, "—");
    lv_obj_set_style_text_color(s_lbl_city, lv_color_white(), 0);
    lv_obj_set_style_text_font(s_lbl_city, &lv_font_montserrat_22, 0);
    lv_obj_align(s_lbl_city, LV_ALIGN_TOP_LEFT, 16, 80);

    s_lbl_temp = lv_label_create(s_panel);
    lv_label_set_text(s_lbl_temp, "-- °C");
    lv_obj_set_style_text_color(s_lbl_temp, lv_color_white(), 0);
    lv_obj_set_style_text_font(s_lbl_temp, &lv_font_montserrat_48, 0);
    lv_obj_align(s_lbl_temp, LV_ALIGN_TOP_LEFT, 16, 120);

    s_lbl_desc = lv_label_create(s_panel);
    lv_label_set_text(s_lbl_desc, "");
    lv_obj_set_style_text_color(s_lbl_desc, lv_color_hex(0xE0E0E0), 0);
    lv_obj_set_style_text_font(s_lbl_desc, &lv_font_montserrat_20, 0);
    lv_obj_align(s_lbl_desc, LV_ALIGN_TOP_LEFT, 16, 190);

    s_lbl_details = lv_label_create(s_panel);
    lv_label_set_text(s_lbl_details, "");
    lv_obj_set_style_text_color(s_lbl_details, lv_color_hex(0xCCCCCC), 0);
    lv_obj_align(s_lbl_details, LV_ALIGN_TOP_LEFT, 16, 230);

    s_status = lv_label_create(s_panel);
    lv_label_set_text(s_status, "Escribe una ciudad y busca");
    lv_obj_set_style_text_color(s_status, lv_color_hex(0xA0A0A0), 0);
    lv_obj_align(s_status, LV_ALIGN_BOTTOM_LEFT, 16, -12);

    s_spinner = lv_spinner_create(s_panel);
    lv_obj_set_size(s_spinner, 40, 40);
    lv_obj_align(s_spinner, LV_ALIGN_BOTTOM_RIGHT, -16, -8);
    lv_obj_add_flag(s_spinner, LV_OBJ_FLAG_HIDDEN);

    s_kb = lv_keyboard_create(s_screen);
    lv_obj_set_size(s_kb, LV_PCT(100), 180);
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_kb, on_kb_ready, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(s_kb, on_kb_ready, LV_EVENT_CANCEL, NULL);

    ui_add_brightness_slider(s_screen);
}

void ui_weather_show(void)
{
    if (s_screen) {
        lv_screen_load(s_screen);
    }
}

lv_obj_t *ui_weather_get_screen(void)
{
    return s_screen;
}
