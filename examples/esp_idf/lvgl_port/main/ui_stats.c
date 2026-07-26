#include "ui_stats.h"

#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "ui_stats";

static lv_obj_t *s_panel;
static lv_obj_t *s_label;
static lv_timer_t *s_timer;
static volatile uint32_t s_frame_count;
static uint32_t s_last_frames;
static int64_t s_last_us;
static bool s_collapsed;

static void on_refr_ready(lv_event_t *e)
{
    (void)e;
    s_frame_count++;
}

static int calc_cpu_load_percent(void)
{
#if configGENERATE_RUN_TIME_STATS
    UBaseType_t n = uxTaskGetNumberOfTasks();
    TaskStatus_t *status = pvPortMalloc(n * sizeof(TaskStatus_t));
    if (!status) {
        return -1;
    }

    uint32_t total = 0;
    UBaseType_t got = uxTaskGetSystemState(status, n, &total);
    if (got == 0 || total == 0) {
        vPortFree(status);
        return -1;
    }

    uint32_t idle = 0;
    for (UBaseType_t i = 0; i < got; i++) {
        const char *name = status[i].pcTaskName;
        if (name && (strncmp(name, "IDLE", 4) == 0)) {
            idle += status[i].ulRunTimeCounter;
        }
    }
    vPortFree(status);

    uint32_t busy = (total > idle) ? (total - idle) : 0;
    return (int)((busy * 100U) / total);
#else
    return -1;
#endif
}

static int find_task_stack_hwm(const char *task_name)
{
#if configUSE_TRACE_FACILITY
    UBaseType_t n = uxTaskGetNumberOfTasks();
    TaskStatus_t *status = pvPortMalloc(n * sizeof(TaskStatus_t));
    if (!status) {
        return -1;
    }
    UBaseType_t got = uxTaskGetSystemState(status, n, NULL);
    int hwm = -1;
    for (UBaseType_t i = 0; i < got; i++) {
        if (status[i].pcTaskName && strcmp(status[i].pcTaskName, task_name) == 0) {
            hwm = (int)status[i].usStackHighWaterMark;
            break;
        }
    }
    vPortFree(status);
    return hwm;
#else
    (void)task_name;
    return -1;
#endif
}

static void update_label(void)
{
    if (!s_label) {
        return;
    }

    int64_t now = esp_timer_get_time();
    uint32_t frames = s_frame_count;
    uint32_t df = frames - s_last_frames;
    int64_t dt = now - s_last_us;
    int fps = 0;
    if (dt > 0) {
        fps = (int)((df * 1000000LL) / dt);
    }
    s_last_frames = frames;
    s_last_us = now;

    if (s_collapsed) {
        lv_label_set_text_fmt(s_label, "%d FPS", fps);
        return;
    }

    int cpu = calc_cpu_load_percent();
    size_t heap = esp_get_free_heap_size();
    size_t heap_min = esp_get_minimum_free_heap_size();
    size_t psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    int lvgl_hwm = find_task_stack_hwm("LVGL task");

    char line[192];
    if (cpu >= 0) {
        snprintf(line, sizeof(line),
                 "FPS %d  CPU %d%%\n"
                 "Heap %uK (min %uK)\n"
                 "PSRAM %uK\n"
                 "LVGL stk %d",
                 fps, cpu,
                 (unsigned)(heap / 1024), (unsigned)(heap_min / 1024),
                 (unsigned)(psram / 1024),
                 lvgl_hwm);
    } else {
        snprintf(line, sizeof(line),
                 "FPS %d\n"
                 "Heap %uK (min %uK)\n"
                 "PSRAM %uK\n"
                 "LVGL stk %d",
                 fps,
                 (unsigned)(heap / 1024), (unsigned)(heap_min / 1024),
                 (unsigned)(psram / 1024),
                 lvgl_hwm);
    }
    lv_label_set_text(s_label, line);
}

static void on_timer(lv_timer_t *t)
{
    (void)t;
    update_label();
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    s_collapsed = !s_collapsed;
    if (s_collapsed) {
        lv_obj_set_size(s_panel, 72, 28);
    } else {
        lv_obj_set_size(s_panel, 168, 88);
    }
    update_label();
}

esp_err_t ui_stats_start(void)
{
    lvgl_port_lock(0);

    lv_display_t *disp = lv_display_get_default();
    if (disp) {
        lv_display_add_event_cb(disp, on_refr_ready, LV_EVENT_REFR_READY, NULL);
    }

    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_panel, 168, 88);
    lv_obj_align(s_panel, LV_ALIGN_TOP_LEFT, 8, 8);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_70, 0);
    lv_obj_set_style_border_width(s_panel, 0, 0);
    lv_obj_set_style_radius(s_panel, 8, 0);
    lv_obj_set_style_pad_all(s_panel, 6, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_panel, on_tap, LV_EVENT_CLICKED, NULL);

    s_label = lv_label_create(s_panel);
    lv_obj_set_style_text_color(s_label, lv_color_hex(0x7CFF9A), 0);
    lv_obj_set_style_text_font(s_label, &lv_font_montserrat_14, 0);
    lv_label_set_text(s_label, "...");
    lv_obj_align(s_label, LV_ALIGN_TOP_LEFT, 0, 0);

    s_last_us = esp_timer_get_time();
    s_last_frames = s_frame_count;
    s_timer = lv_timer_create(on_timer, 1000, NULL);

    lvgl_port_unlock();
    ESP_LOGI(TAG, "stats overlay started (tap to collapse)");
    return ESP_OK;
}
