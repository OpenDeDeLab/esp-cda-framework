#ifndef HAL_INTERFACE_H
#define HAL_INTERFACE_H

#include "esp_err.h"
#include "common_data_types.h"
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
esp_err_t hal_sensor_bus_init(void);
esp_err_t hal_icm42688_init(void);
esp_err_t hal_xv7011_init(void);
esp_err_t hal_imu_init(void);
esp_err_t hal_imu_update(void);
esp_err_t hal_imu_get_sample(im948_sample_t *out_sample);
esp_err_t hal_imu_request_device_status(void);
esp_err_t hal_imu_request_baudrate(void);
esp_err_t hal_imu_get_device_status(im948_device_status_t *out_status);
esp_err_t hal_icm42688_read_raw(icm42688_raw_sample_t *out_sample);
esp_err_t hal_icm42688_convert_raw(const icm42688_raw_sample_t *raw_sample,
                                   icm42688_engineering_sample_t *out_sample);
esp_err_t hal_xv7011_read_raw(xv7011_raw_sample_t *out_sample);

#ifdef __cplusplus
}
#endif

#endif // HAL_INTERFACE_H
