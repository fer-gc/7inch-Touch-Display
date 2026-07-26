#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Vertical brightness slider on the right side of a screen. */
lv_obj_t *ui_add_brightness_slider(lv_obj_t *parent);

#ifdef __cplusplus
}
#endif
