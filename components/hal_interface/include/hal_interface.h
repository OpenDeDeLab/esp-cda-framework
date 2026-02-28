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
 * LED HAL
 *============================================================================*/
esp_err_t hal_led_init(void);
esp_err_t hal_led_set(bool on);
esp_err_t hal_led_toggle(void);

/*==============================================================================
 * Button HAL
 *============================================================================*/
typedef enum {
    HAL_BUTTON_EVENT_SINGLE_CLICK = 0,
    HAL_BUTTON_EVENT_DOUBLE_CLICK,
    HAL_BUTTON_EVENT_LONG_PRESS,
} hal_button_event_t;

typedef void (*hal_button_event_cb_t)(hal_button_event_t event, void *user_ctx);

esp_err_t hal_button_init(hal_button_event_cb_t cb, void *user_ctx);
esp_err_t hal_button_deinit(void);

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
