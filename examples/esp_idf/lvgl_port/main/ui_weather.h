#pragma once

#include "lvgl.h"
#include "weather_client.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ui_weather_wifi_cb_t)(void);

void ui_weather_create(ui_weather_wifi_cb_t on_wifi);
void ui_weather_show(void);
void ui_weather_apply(const weather_info_t *info);
void ui_weather_set_status(const char *text);
lv_obj_t *ui_weather_get_screen(void);

#ifdef __cplusplus
}
#endif
