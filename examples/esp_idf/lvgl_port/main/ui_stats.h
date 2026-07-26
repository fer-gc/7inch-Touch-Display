#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Floating overlay: FPS, CPU, heap, PSRAM. Tap to collapse/expand. */
esp_err_t ui_stats_start(void);

#ifdef __cplusplus
}
#endif
