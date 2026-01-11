// components/app_coordinator/include/app_coordinator.h
// ESP-IDF CDA Template - App Coordinator Header

#pragma once

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"

/**
 * @brief 启动应用协调器
 * @param command_queue 命令队列句柄
 * @param system_event_group 系统事件组句柄
 * @return esp_err_t 操作结果
 */
esp_err_t app_coordinator_start(QueueHandle_t command_queue, EventGroupHandle_t system_event_group);
