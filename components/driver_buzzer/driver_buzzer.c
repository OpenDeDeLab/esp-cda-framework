// components/driver_buzzer/driver_buzzer.c
// ESP-IDF CDA Template - Buzzer Driver (Example)

#include "esp_log.h"
#include "driver/ledc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver_buzzer.h"

static const char *TAG = "DRIVER_BUZZER";

// LEDC configuration - customize for your hardware
#define BUZZER_LEDC_MODE      LEDC_LOW_SPEED_MODE
#define BUZZER_LEDC_TIMER     LEDC_TIMER_0
#define BUZZER_LEDC_CHANNEL   LEDC_CHANNEL_0
#define BUZZER_LEDC_DUTY_RES  LEDC_TIMER_8_BIT
#define BUZZER_DUTY_ON        128  // 50% duty cycle
#define BUZZER_DUTY_OFF       0

static bool s_initialized = false;
static gpio_num_t s_buzzer_gpio = -1;

esp_err_t driver_buzzer_init(gpio_num_t gpio_num, uint32_t freq_hz)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_buzzer_gpio = gpio_num;

    ledc_timer_config_t ledc_timer = {
        .speed_mode       = BUZZER_LEDC_MODE,
        .timer_num        = BUZZER_LEDC_TIMER,
        .duty_resolution  = BUZZER_LEDC_DUTY_RES,
        .freq_hz          = freq_hz,
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));

    ledc_channel_config_t ledc_channel = {
        .speed_mode     = BUZZER_LEDC_MODE,
        .channel        = BUZZER_LEDC_CHANNEL,
        .timer_sel      = BUZZER_LEDC_TIMER,
        .intr_type      = LEDC_INTR_DISABLE,
        .gpio_num       = s_buzzer_gpio,
        .duty           = 0,
        .hpoint         = 0
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel));

    s_initialized = true;
    ESP_LOGI(TAG, "Buzzer initialized on GPIO %d", gpio_num);
    return ESP_OK;
}

esp_err_t driver_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    for (int i = 0; i < count; i++) {
        ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, BUZZER_DUTY_ON);
        ledc_update_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL);
        vTaskDelay(pdMS_TO_TICKS(duration_ms));

        ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, BUZZER_DUTY_OFF);
        ledc_update_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL);

        if (i < count - 1) {
            vTaskDelay(pdMS_TO_TICKS(interval_ms));
        }
    }
    return ESP_OK;
}

esp_err_t driver_buzzer_deinit(void)
{
    if (!s_initialized) {
        return ESP_OK;
    }
    ledc_stop(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, 0);
    gpio_reset_pin(s_buzzer_gpio);
    s_initialized = false;
    return ESP_OK;
}
