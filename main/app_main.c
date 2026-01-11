/* main/app_main.c - ESP-IDF CDA Template Entry Point */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "common_data_types.h"
#include "app_coordinator.h"

static const char *TAG = "APP_MAIN";

#define COMMAND_QUEUE_LENGTH 10

void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP-IDF CDA Template Starting ===");

    // 初始化 NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 创建系统通信资源
    QueueHandle_t command_queue = xQueueCreate(COMMAND_QUEUE_LENGTH, sizeof(app_message_t));
    EventGroupHandle_t system_event_group = xEventGroupCreate();

    if (!command_queue || !system_event_group) {
        ESP_LOGE(TAG, "Failed to create system resources");
        return;
    }

    // 启动应用协调器
    ESP_ERROR_CHECK(app_coordinator_start(command_queue, system_event_group));

    ESP_LOGI(TAG, "=== System Initialization Complete ===");
}
