#include "weather_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "weather";

#define HTTP_RESP_MAX (8 * 1024)

typedef struct {
    char *buf;
    int len;
    int cap;
} http_buf_t;

weather_category_t weather_code_to_category(int code)
{
    if (code == 0) {
        return WEATHER_CAT_CLEAR;
    }
    if (code >= 1 && code <= 3) {
        return WEATHER_CAT_CLOUDY;
    }
    if (code == 45 || code == 48) {
        return WEATHER_CAT_FOG;
    }
    if (code >= 51 && code <= 57) {
        return WEATHER_CAT_DRIZZLE;
    }
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) {
        return WEATHER_CAT_RAIN;
    }
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
        return WEATHER_CAT_SNOW;
    }
    if (code >= 95 && code <= 99) {
        return WEATHER_CAT_THUNDERSTORM;
    }
    return WEATHER_CAT_CLOUDY;
}

const char *weather_category_description(weather_category_t cat)
{
    switch (cat) {
    case WEATHER_CAT_CLEAR: return "Despejado";
    case WEATHER_CAT_CLOUDY: return "Nublado";
    case WEATHER_CAT_FOG: return "Niebla";
    case WEATHER_CAT_DRIZZLE: return "Llovizna";
    case WEATHER_CAT_RAIN: return "Lluvia";
    case WEATHER_CAT_SNOW: return "Nieve";
    case WEATHER_CAT_THUNDERSTORM: return "Tormenta";
    default: return "Desconocido";
    }
}

const char *weather_category_bg_path(weather_category_t cat)
{
    switch (cat) {
    case WEATHER_CAT_CLEAR: return "S:bg_clear.jpg";
    case WEATHER_CAT_CLOUDY: return "S:bg_cloudy.jpg";
    case WEATHER_CAT_FOG: return "S:bg_fog.jpg";
    case WEATHER_CAT_DRIZZLE: return "S:bg_drizzle.jpg";
    case WEATHER_CAT_RAIN: return "S:bg_rain.jpg";
    case WEATHER_CAT_SNOW: return "S:bg_snow.jpg";
    case WEATHER_CAT_THUNDERSTORM: return "S:bg_thunder.jpg";
    default: return "S:bg_cloudy.jpg";
    }
}

uint32_t weather_category_color(weather_category_t cat)
{
    switch (cat) {
    case WEATHER_CAT_CLEAR: return 0x4A90D9;
    case WEATHER_CAT_CLOUDY: return 0x6B7B8C;
    case WEATHER_CAT_FOG: return 0x9AA5B1;
    case WEATHER_CAT_DRIZZLE: return 0x5C7A8A;
    case WEATHER_CAT_RAIN: return 0x3D5A80;
    case WEATHER_CAT_SNOW: return 0xB8C5D6;
    case WEATHER_CAT_THUNDERSTORM: return 0x2C3E50;
    default: return 0x34495E;
    }
}

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    http_buf_t *hb = (http_buf_t *)evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_DATA) {
        if (!hb || !hb->buf) {
            return ESP_OK;
        }
        if (hb->len + evt->data_len + 1 > hb->cap) {
            return ESP_OK;
        }
        memcpy(hb->buf + hb->len, evt->data, evt->data_len);
        hb->len += evt->data_len;
        hb->buf[hb->len] = '\0';
    }
    return ESP_OK;
}

static esp_err_t http_get(const char *url, char *out, int out_cap, int *out_len)
{
    http_buf_t hb = {
        .buf = out,
        .len = 0,
        .cap = out_cap,
    };
    if (out && out_cap > 0) {
        out[0] = '\0';
    }

    esp_http_client_config_t cfg = {
        .url = url,
        .event_handler = http_event_handler,
        .user_data = &hb,
        .timeout_ms = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP failed: %s", esp_err_to_name(err));
        return err;
    }
    if (status != 200) {
        ESP_LOGE(TAG, "HTTP status %d", status);
        return ESP_FAIL;
    }
    if (out_len) {
        *out_len = hb.len;
    }
    return ESP_OK;
}

static void url_encode_query(const char *in, char *out, size_t out_len)
{
    static const char *hex = "0123456789ABCDEF";
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 4 < out_len; i++) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out[o++] = (char)c;
        } else if (c == ' ') {
            out[o++] = '%';
            out[o++] = '2';
            out[o++] = '0';
        } else {
            out[o++] = '%';
            out[o++] = hex[(c >> 4) & 0xF];
            out[o++] = hex[c & 0xF];
        }
    }
    out[o] = '\0';
}

static esp_err_t geocode_city(const char *city, weather_info_t *out)
{
    char enc[128];
    url_encode_query(city, enc, sizeof(enc));

    char url[256];
    snprintf(url, sizeof(url),
             "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=es",
             enc);

    char *resp = malloc(HTTP_RESP_MAX);
    if (!resp) {
        return ESP_ERR_NO_MEM;
    }

    int len = 0;
    esp_err_t err = http_get(url, resp, HTTP_RESP_MAX, &len);
    if (err != ESP_OK) {
        free(resp);
        return err;
    }

    cJSON *root = cJSON_Parse(resp);
    free(resp);
    if (!root) {
        return ESP_FAIL;
    }

    cJSON *results = cJSON_GetObjectItem(root, "results");
    if (!cJSON_IsArray(results) || cJSON_GetArraySize(results) < 1) {
        cJSON_Delete(root);
        return ESP_ERR_NOT_FOUND;
    }

    cJSON *item = cJSON_GetArrayItem(results, 0);
    cJSON *name = cJSON_GetObjectItem(item, "name");
    cJSON *country = cJSON_GetObjectItem(item, "country_code");
    cJSON *lat = cJSON_GetObjectItem(item, "latitude");
    cJSON *lon = cJSON_GetObjectItem(item, "longitude");

    if (!cJSON_IsString(name) || !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon)) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    strlcpy(out->city, name->valuestring, sizeof(out->city));
    if (cJSON_IsString(country)) {
        strlcpy(out->country, country->valuestring, sizeof(out->country));
    } else {
        out->country[0] = '\0';
    }
    out->latitude = (float)lat->valuedouble;
    out->longitude = (float)lon->valuedouble;

    cJSON_Delete(root);
    return ESP_OK;
}

static esp_err_t fetch_forecast(weather_info_t *out)
{
    char url[320];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
             "&timezone=auto",
             out->latitude, out->longitude);

    char *resp = malloc(HTTP_RESP_MAX);
    if (!resp) {
        return ESP_ERR_NO_MEM;
    }

    int len = 0;
    esp_err_t err = http_get(url, resp, HTTP_RESP_MAX, &len);
    if (err != ESP_OK) {
        free(resp);
        return err;
    }

    cJSON *root = cJSON_Parse(resp);
    free(resp);
    if (!root) {
        return ESP_FAIL;
    }

    cJSON *current = cJSON_GetObjectItem(root, "current");
    if (!cJSON_IsObject(current)) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    cJSON *temp = cJSON_GetObjectItem(current, "temperature_2m");
    cJSON *hum = cJSON_GetObjectItem(current, "relative_humidity_2m");
    cJSON *code = cJSON_GetObjectItem(current, "weather_code");
    cJSON *wind = cJSON_GetObjectItem(current, "wind_speed_10m");

    out->temperature_c = cJSON_IsNumber(temp) ? (float)temp->valuedouble : 0.0f;
    out->humidity = cJSON_IsNumber(hum) ? (float)hum->valuedouble : 0.0f;
    out->wind_kmh = cJSON_IsNumber(wind) ? (float)wind->valuedouble : 0.0f;
    out->weather_code = cJSON_IsNumber(code) ? code->valueint : 0;
    out->category = weather_code_to_category(out->weather_code);
    strlcpy(out->description, weather_category_description(out->category), sizeof(out->description));

    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t weather_fetch_by_city(const char *city, weather_info_t *out)
{
    if (!city || !city[0] || !out) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out, 0, sizeof(*out));
    esp_err_t err = geocode_city(city, out);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "geocode failed: %s", esp_err_to_name(err));
        return err;
    }
    err = fetch_forecast(out);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "forecast failed: %s", esp_err_to_name(err));
    }
    return err;
}
