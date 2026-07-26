#include "ui_common.h"

#include "backlight.h"

static void on_brightness_changed(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    int32_t v = lv_slider_get_value(slider);
    backlight_set_percent((uint8_t)v);
}

lv_obj_t *ui_add_brightness_slider(lv_obj_t *parent)
{
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_set_size(cont, 56, 220);
    lv_obj_align(cont, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_bg_opa(cont, LV_OPA_50, 0);
    lv_obj_set_style_bg_color(cont, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(cont, 0, 0);
    lv_obj_set_style_radius(cont, 12, 0);
    lv_obj_set_style_pad_all(cont, 6, 0);
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *icon = lv_label_create(cont);
    lv_label_set_text(icon, LV_SYMBOL_EYE_OPEN);
    lv_obj_set_style_text_color(icon, lv_color_white(), 0);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t *slider = lv_slider_create(cont);
    lv_obj_set_size(slider, 22, 150);
    lv_obj_align(slider, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_slider_set_range(slider, 5, 100);
    lv_slider_set_value(slider, backlight_get_percent(), LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, on_brightness_changed, LV_EVENT_VALUE_CHANGED, NULL);

    return slider;
}
