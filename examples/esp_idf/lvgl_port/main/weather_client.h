#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WEATHER_CAT_CLEAR = 0,
    WEATHER_CAT_CLOUDY,
    WEATHER_CAT_FOG,
    WEATHER_CAT_DRIZZLE,
    WEATHER_CAT_RAIN,
    WEATHER_CAT_SNOW,
    WEATHER_CAT_THUNDERSTORM,
    WEATHER_CAT_COUNT
} weather_category_t;

typedef struct {
    char city[64];
    char country[8];
    float latitude;
    float longitude;
    float temperature_c;
    float humidity;
    float wind_kmh;
    int weather_code;
    weather_category_t category;
    char description[48];
} weather_info_t;

weather_category_t weather_code_to_category(int code);
const char *weather_category_description(weather_category_t cat);
const char *weather_category_bg_path(weather_category_t cat);
uint32_t weather_category_color(weather_category_t cat);

esp_err_t weather_fetch_by_city(const char *city, weather_info_t *out);

#ifdef __cplusplus
}
#endif
