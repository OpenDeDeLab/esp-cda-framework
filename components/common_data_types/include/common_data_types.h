// components/common_data_types/include/common_data_types.h
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"

/*==============================================================================
 * 应用命令枚举 - 用户根据需求添加
 *============================================================================*/
typedef enum {
    // --- 按键相关命令（示例）---
    CMD_BUTTON_SINGLE_CLICK = 0,
    CMD_BUTTON_DOUBLE_CLICK,
    CMD_BUTTON_LONG_PRESS,

    // --- 系统命令 ---
    CMD_SYSTEM_INIT_COMPLETE,
    CMD_SYSTEM_ERROR,

    // --- 用户自定义命令从这里开始 ---
    // CMD_YOUR_CUSTOM_COMMAND,

} app_command_t;

/*==============================================================================
 * 应用消息结构体
 *============================================================================*/
typedef struct {
    app_command_t command;
    int           value;
    char          payload[80];

    // --- 用户自定义数据字段从这里开始 ---
    // your_custom_data_t custom_data;

} app_message_t;

/*==============================================================================
 * 系统事件位定义
 *============================================================================*/
#define SYSTEM_READY_BIT                (1 << 0)
#define SYSTEM_ERROR_BIT                (1 << 1)

// --- 用户自定义事件位从这里开始 ---
// #define YOUR_COMPONENT_READY_BIT      (1 << 2)

/*==============================================================================
 * 组件统一接口定义
 *============================================================================*/

/**
 * @brief 组件操作接口（可选实现）
 * 用于统一组件生命周期管理，各组件按需实现
 */
typedef struct {
    const char *name;
    esp_err_t (*init)(QueueHandle_t queue, EventGroupHandle_t events);
    esp_err_t (*start)(void);
    esp_err_t (*stop)(void);
    esp_err_t (*prepare_for_sleep)(void);
} component_ops_t;

/**
 * @brief 组件注册宏（简化注册）
 */
#define COMPONENT_DEFINE(comp_name, init_fn, start_fn, stop_fn, sleep_fn) \
    static const component_ops_t comp_name##_ops = { \
        .name = #comp_name, \
        .init = init_fn, \
        .start = start_fn, \
        .stop = stop_fn, \
        .prepare_for_sleep = sleep_fn \
    }
