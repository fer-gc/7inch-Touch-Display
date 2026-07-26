#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ui_wifi_connected_cb_t)(void);

void ui_wifi_create(ui_wifi_connected_cb_t on_connected);
void ui_wifi_show(void);
void ui_wifi_set_status(const char *text);
lv_obj_t *ui_wifi_get_screen(void);

#ifdef __cplusplus
}
#endif
