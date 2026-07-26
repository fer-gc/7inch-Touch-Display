#include "backlight.h"

#include "board.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "backlight";

#define BL_LEDC_MODE      LEDC_LOW_SPEED_MODE
#define BL_LEDC_TIMER     LEDC_TIMER_0
#define BL_LEDC_CHANNEL   LEDC_CHANNEL_0
#define BL_LEDC_DUTY_RES  LEDC_TIMER_10_BIT
#define BL_LEDC_FREQ_HZ   5000
#define BL_DUTY_MAX       ((1 << 10) - 1)

static uint8_t s_percent = 80;

esp_err_t backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = BL_LEDC_MODE,
        .duty_resolution = BL_LEDC_DUTY_RES,
        .timer_num = BL_LEDC_TIMER,
        .freq_hz = BL_LEDC_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "timer config failed");

    ledc_channel_config_t ch = {
        .gpio_num = GPIO_LCD_BL,
        .speed_mode = BL_LEDC_MODE,
        .channel = BL_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = BL_LEDC_TIMER,
        .duty = (BL_DUTY_MAX * s_percent) / 100,
        .hpoint = 0,
        .flags.output_invert = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ch), TAG, "channel config failed");
    ESP_LOGI(TAG, "PWM backlight on GPIO %d (%u%%)", (int)GPIO_LCD_BL, (unsigned)s_percent);
    return ESP_OK;
}

void backlight_set_percent(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    /* Keep a small minimum so the UI stays usable */
    if (percent < 5) {
        percent = 5;
    }
    s_percent = percent;
    uint32_t duty = (BL_DUTY_MAX * (uint32_t)percent) / 100;
    ledc_set_duty(BL_LEDC_MODE, BL_LEDC_CHANNEL, duty);
    ledc_update_duty(BL_LEDC_MODE, BL_LEDC_CHANNEL);
}

uint8_t backlight_get_percent(void)
{
    return s_percent;
}
