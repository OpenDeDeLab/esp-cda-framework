#ifndef HAL_INTERFACE_H
#define HAL_INTERFACE_H

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*==============================================================================
 * 蜂鸣器 HAL（示例）
 *============================================================================*/
esp_err_t hal_buzzer_init(void);
esp_err_t hal_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms);

/*==============================================================================
 * 用户自定义 HAL 接口从这里开始
 *
 * 示例：
 * esp_err_t hal_led_init(void);
 * esp_err_t hal_led_set_color(uint8_t r, uint8_t g, uint8_t b);
 * esp_err_t hal_sensor_read(int16_t *value);
 *============================================================================*/

#ifdef __cplusplus
}
#endif

#endif // HAL_INTERFACE_H
