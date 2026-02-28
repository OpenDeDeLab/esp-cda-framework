#include "hal_interface.h"
#include <stdio.h>

static bool s_led_on = false;

/*==============================================================================
 * 蜂鸣器 HAL Mock 实现（示例）
 *============================================================================*/
esp_err_t hal_buzzer_init(void) {
    printf("[HAL_MOCK] Buzzer initialized\n");
    return ESP_OK;
}

esp_err_t hal_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms) {
    printf("[HAL_MOCK] Buzzer beep: count=%d, duration=%lu ms, interval=%lu ms\n",
           count, (unsigned long)duration_ms, (unsigned long)interval_ms);
    return ESP_OK;
}

esp_err_t hal_led_init(void)
{
    s_led_on = false;
    printf("[HAL_MOCK] LED initialized\n");
    return ESP_OK;
}

esp_err_t hal_led_set(bool on)
{
    s_led_on = on;
    printf("[HAL_MOCK] LED set: %s\n", on ? "ON" : "OFF");
    return ESP_OK;
}

esp_err_t hal_led_toggle(void)
{
    return hal_led_set(!s_led_on);
}

esp_err_t hal_button_init(hal_button_event_cb_t cb, void *user_ctx)
{
    (void)user_ctx;
    if (cb == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    printf("[HAL_MOCK] Button initialized\n");
    return ESP_OK;
}

esp_err_t hal_button_deinit(void)
{
    printf("[HAL_MOCK] Button deinitialized\n");
    return ESP_OK;
}

/*==============================================================================
 * 用户自定义 HAL Mock 实现从这里开始
 *============================================================================*/
