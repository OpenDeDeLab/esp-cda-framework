#include "hal_interface.h"
#include "driver_buzzer.h"
#include "esp_log.h"

static const char *TAG = "HAL_ESP32";

/*==============================================================================
 * 蜂鸣器 HAL 实现（示例）
 *============================================================================*/
esp_err_t hal_buzzer_init(void) {
    ESP_LOGI(TAG, "Buzzer HAL initialized");
    return ESP_OK;
}

esp_err_t hal_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms) {
    return driver_buzzer_beep(count, duration_ms, interval_ms);
}

/*==============================================================================
 * 用户自定义 HAL 实现从这里开始
 *============================================================================*/
