#include "hal_interface.h"
#include <stdio.h>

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

/*==============================================================================
 * 用户自定义 HAL Mock 实现从这里开始
 *============================================================================*/
