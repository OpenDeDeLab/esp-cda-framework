// components/app_coordinator/app_coordinator.c
// ESP-IDF CDA Template - App Coordinator (Simplified)

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "app_coordinator.h"
#include "common_data_types.h"
#include "hal_interface.h"
#include "feature_feedback_manager.h"

static const char *TAG = "APP_COORDINATOR";

/*==============================================================================
 * 应用状态机枚举 - 用户根据需求修改
 *============================================================================*/
typedef enum {
    APP_STATE_INIT,
    APP_STATE_RUNNING,
    // 用户自定义状态从这里开始
    // APP_STATE_YOUR_STATE,
} app_state_t;

/*==============================================================================
 * 任务参数
 *============================================================================*/
typedef struct {
    QueueHandle_t command_queue;
    EventGroupHandle_t event_group;
} coordinator_params_t;

static QueueHandle_t s_command_queue = NULL;
static EventGroupHandle_t s_event_group = NULL;

/*==============================================================================
 * 主协调器任务
 *============================================================================*/
static void app_coordinator_task(void *pvParameters)
{
    coordinator_params_t *params = (coordinator_params_t *)pvParameters;
    QueueHandle_t command_queue = params->command_queue;
    EventGroupHandle_t event_group = params->event_group;
    free(params);

    s_command_queue = command_queue;
    s_event_group = event_group;

    app_state_t current_state = APP_STATE_INIT;
    app_message_t received_message;

    // 初始化 HAL
    hal_buzzer_init();

    // 初始化 Feature
    feature_feedback_manager_init();

    ESP_LOGI(TAG, "=== App Coordinator Started ===");

    // 启动提示音
    hal_buzzer_beep(2, 100, 50);

    current_state = APP_STATE_RUNNING;

    while (1) {
        // 等待消息
        if (xQueueReceive(command_queue, &received_message, pdMS_TO_TICKS(100)) == pdPASS) {

            // 处理消息
            switch (received_message.command) {
                case CMD_BUTTON_SINGLE_CLICK:
                    ESP_LOGI(TAG, "Button single click received");
                    feature_feedback_show(FEEDBACK_SUCCESS);
                    break;

                case CMD_BUTTON_DOUBLE_CLICK:
                    ESP_LOGI(TAG, "Button double click received");
                    feature_feedback_show(FEEDBACK_WARNING);
                    break;

                case CMD_BUTTON_LONG_PRESS:
                    ESP_LOGI(TAG, "Button long press received");
                    feature_feedback_show(FEEDBACK_ERROR);
                    break;

                case CMD_SYSTEM_INIT_COMPLETE:
                    ESP_LOGI(TAG, "System init complete");
                    break;

                case CMD_SYSTEM_ERROR:
                    ESP_LOGE(TAG, "System error received");
                    feature_feedback_show(FEEDBACK_ERROR);
                    break;

                // 用户自定义命令处理从这里开始
                // case CMD_YOUR_COMMAND:
                //     break;

                default:
                    ESP_LOGD(TAG, "Unknown command: %d", received_message.command);
                    break;
            }
        }

        // 状态机处理
        switch (current_state) {
            case APP_STATE_INIT:
                // 初始化逻辑
                current_state = APP_STATE_RUNNING;
                break;

            case APP_STATE_RUNNING:
                // 主运行逻辑
                break;

            // 用户自定义状态处理从这里开始
            // case APP_STATE_YOUR_STATE:
            //     break;

            default:
                break;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/*==============================================================================
 * 公共 API
 *============================================================================*/
esp_err_t app_coordinator_start(QueueHandle_t command_queue, EventGroupHandle_t system_event_group)
{
    if (command_queue == NULL || system_event_group == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    coordinator_params_t *params = malloc(sizeof(coordinator_params_t));
    if (params == NULL) {
        return ESP_ERR_NO_MEM;
    }
    params->command_queue = command_queue;
    params->event_group = system_event_group;

    BaseType_t ret = xTaskCreate(
        app_coordinator_task,
        "app_coordinator",
        4096,
        params,
        5,
        NULL);

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create app_coordinator_task");
        free(params);
        return ESP_FAIL;
    }

    return ESP_OK;
}
