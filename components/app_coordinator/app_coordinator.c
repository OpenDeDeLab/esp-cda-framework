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
#include "feature_button_led_controller.h"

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

static bool map_button_event_to_command(hal_button_event_t event, app_command_t *out_command)
{
    if (out_command == NULL) {
        return false;
    }

    switch (event) {
        case HAL_BUTTON_EVENT_SINGLE_CLICK:
            *out_command = CMD_BUTTON_SINGLE_CLICK;
            return true;
        case HAL_BUTTON_EVENT_DOUBLE_CLICK:
            *out_command = CMD_BUTTON_DOUBLE_CLICK;
            return true;
        case HAL_BUTTON_EVENT_LONG_PRESS:
            *out_command = CMD_BUTTON_LONG_PRESS;
            return true;
        default:
            return false;
    }
}

static void hal_button_event_callback(hal_button_event_t event, void *user_ctx)
{
    QueueHandle_t queue = (QueueHandle_t)user_ctx;
    app_command_t command = CMD_SYSTEM_ERROR;
    if (queue == NULL || !map_button_event_to_command(event, &command)) {
        return;
    }

    app_message_t msg = { 0 };
    msg.command = command;
    msg.value = (int)(esp_timer_get_time() / 1000ULL);

    if (xQueueSend(queue, &msg, 0) != pdPASS) {
        ESP_LOGW(TAG, "Button event dropped due to full queue");
    }
}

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
    ESP_ERROR_CHECK(hal_buzzer_init());
    ESP_ERROR_CHECK(hal_led_init());
    ESP_ERROR_CHECK(hal_button_init(hal_button_event_callback, command_queue));

    // 初始化 Feature
    ESP_ERROR_CHECK(feature_feedback_manager_init());
    ESP_ERROR_CHECK(feature_button_led_controller_init());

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
                    ESP_ERROR_CHECK(feature_button_led_controller_handle_command(
                        CMD_BUTTON_SINGLE_CLICK, (uint32_t)(esp_timer_get_time() / 1000ULL)));
                    break;

                case CMD_BUTTON_DOUBLE_CLICK:
                    ESP_LOGI(TAG, "Button double click received");
                    ESP_ERROR_CHECK(feature_button_led_controller_handle_command(
                        CMD_BUTTON_DOUBLE_CLICK, (uint32_t)(esp_timer_get_time() / 1000ULL)));
                    break;

                case CMD_BUTTON_LONG_PRESS:
                    ESP_LOGI(TAG, "Button long press received");
                    ESP_ERROR_CHECK(feature_button_led_controller_handle_command(
                        CMD_BUTTON_LONG_PRESS, (uint32_t)(esp_timer_get_time() / 1000ULL)));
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

        ESP_ERROR_CHECK(feature_button_led_controller_tick((uint32_t)(esp_timer_get_time() / 1000ULL)));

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
