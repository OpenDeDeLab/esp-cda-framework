// components/driver_buzzer/include/driver_buzzer.h
#pragma once

#include "esp_err.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化蜂鸣器驱动
 *
 * @param gpio_num 用于驱动蜂鸣器的GPIO引脚号
 * @param freq_hz 蜂鸣器的驱动频率 (例如 4000Hz)
 * @return esp_err_t 初始化结果
 */
esp_err_t driver_buzzer_init(gpio_num_t gpio_num, uint32_t freq_hz);

/**
 * @brief 控制蜂鸣器发出哔声
 *
 * @param count 哔声次数
 * @param duration_ms 每次哔声的持续时间（毫秒）
 * @param interval_ms 两次哔声之间的间隔时间（毫秒）
 * @return esp_err_t 操作结果
 */
esp_err_t driver_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms);

/**
 * @brief 销毁蜂鸣器驱动，释放资源
 *
 * @return esp_err_t 操作结果
 */
esp_err_t driver_buzzer_deinit(void);

#ifdef __cplusplus
}
#endif