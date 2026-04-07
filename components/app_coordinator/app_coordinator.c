// components/app_coordinator/app_coordinator.c
// ESP-IDF CDA Template - App Coordinator (Simplified)

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <stdio.h>

#include "app_coordinator.h"
#include "common_data_types.h"
#include "hal_interface.h"
#include "feature_feedback_manager.h"
#include "feature_button_led_controller.h"
#include "service_icm_im948_benchmark.h"
#include "service_icm42688_vqf.h"
#include "service_sensor_sampler.h"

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
#if CONFIG_APP_USE_VQF_SERVICE
static int64_t s_last_diag_us = 0;
static bool s_vqf_diag_header_printed = false;
#elif !CONFIG_APP_USE_IM948_BENCHMARK_SERVICE
static int64_t s_last_im948_diag_us = 0;
static bool s_im948_diag_header_printed = false;
#endif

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

#if CONFIG_APP_USE_VQF_SERVICE
static void print_vqf_diag_header_if_needed(void)
{
    if (s_vqf_diag_header_printed) {
        return;
    }

    printf("\n=== VQF Diagnostics ===\n");
    printf("Sensor ODR: 500 Hz\n");
    printf("VQF update rate: 250 Hz (Ts=0.004)\n");
    printf("VQF precision: %s\n",
#ifdef VQF_SINGLE_PRECISION
           "float");
#else
           "double");
#endif
    printf("CSV header follows:\n");

#if CONFIG_APP_VQF_DIAG_FULL
    printf("roll,pitch,yaw,qw,qx,qy,qz,gx,gy,gz,ax,ay,az,anorm,bx,by,bz,dgz,rest,dt,dur,overrun\n");
#elif CONFIG_APP_VQF_DIAG_COMPACT
    printf("roll,pitch,yaw,rest,bias_z_dps,dt,dur,overrun\n");
#endif

    s_vqf_diag_header_printed = true;
}
#endif

#if !CONFIG_APP_USE_VQF_SERVICE && !CONFIG_APP_USE_IM948_BENCHMARK_SERVICE
static void print_im948_diag_header_if_needed(void)
{
    if (s_im948_diag_header_printed) {
        return;
    }

    printf("\n=== IM948 Diagnostics ===\n");
    printf("CSV header follows:\n");
    printf("im948_t_us,qw,qx,qy,qz,roll,pitch,yaw,ax,ay,az,gx,gy,gz\n");
    s_im948_diag_header_printed = true;
}
#endif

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
#if CONFIG_APP_USE_VQF_SERVICE
    ESP_ERROR_CHECK(service_icm42688_vqf_init());
    ESP_ERROR_CHECK(service_icm42688_vqf_start());
#elif CONFIG_APP_USE_IM948_BENCHMARK_SERVICE
    ESP_ERROR_CHECK(service_icm_im948_benchmark_init());
    ESP_ERROR_CHECK(service_icm_im948_benchmark_start());
#else
    ESP_ERROR_CHECK(service_sensor_sampler_init());
    ESP_ERROR_CHECK(service_sensor_sampler_start());
#endif

    ESP_LOGI(TAG, "=== App Coordinator Started ===");

    // 启动提示音
    hal_buzzer_beep(2, 100, 50);

    current_state = APP_STATE_RUNNING;

    while (1) {
        TickType_t queue_wait_ticks =
#if CONFIG_APP_USE_VQF_SERVICE
            pdMS_TO_TICKS(1);
#elif CONFIG_APP_USE_IM948_BENCHMARK_SERVICE
            pdMS_TO_TICKS(100);
#else
            pdMS_TO_TICKS(100);
#endif
        // 等待消息
        if (xQueueReceive(command_queue, &received_message, queue_wait_ticks) == pdPASS) {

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
#if CONFIG_APP_USE_VQF_SERVICE
#if !CONFIG_APP_VQF_DIAG_OFF
                print_vqf_diag_header_if_needed();
                if (esp_timer_get_time() - s_last_diag_us >= 10000) {
                    icm42688_vqf_sample_t sample = { 0 };
                    if (service_icm42688_vqf_get_latest(&sample) == ESP_OK && sample.valid) {
#if CONFIG_APP_VQF_DIAG_FULL
                        printf("%.2f,%.2f,%.2f,"
                               "%.4f,%.4f,%.4f,%.4f,"
                               "%.5f,%.5f,%.5f,"
                               "%.3f,%.3f,%.3f,%.3f,"
                               "%.4f,%.4f,%.4f,"
                               "%.6f,"
                               "%d,%.0f,%.0f,%lu\n",
                               sample.euler_deg.x, sample.euler_deg.y, sample.euler_deg.z,
                               sample.quat6d_wxyz[0], sample.quat6d_wxyz[1],
                               sample.quat6d_wxyz[2], sample.quat6d_wxyz[3],
                               sample.gyro_radps.x, sample.gyro_radps.y, sample.gyro_radps.z,
                               sample.accel_mps2.x, sample.accel_mps2.y, sample.accel_mps2.z,
                               sample.acc_norm,
                               sample.bias_radps[0] * 57.2957795f,
                               sample.bias_radps[1] * 57.2957795f,
                               sample.bias_radps[2] * 57.2957795f,
                               sample.gyro_radps.z - sample.bias_radps[2],
                               sample.rest_detected ? 1 : 0,
                               sample.dt_s * 1e6f,
                               (float) sample.update_duration_us,
                               (unsigned long) sample.overrun_count);
#elif CONFIG_APP_VQF_DIAG_COMPACT
                        printf("%.3f,%.3f,%.3f,%d,%.4f,%.0f,%.0f,%lu\n",
                               sample.euler_deg.x,
                               sample.euler_deg.y,
                               sample.euler_deg.z,
                               sample.rest_detected ? 1 : 0,
                               sample.bias_z_dps,
                               sample.dt_s * 1e6f,
                               (float) sample.update_duration_us,
                               (unsigned long) sample.overrun_count);
#endif
                    }
                    s_last_diag_us = esp_timer_get_time();
                }
#endif
#elif !CONFIG_APP_USE_IM948_BENCHMARK_SERVICE
                print_im948_diag_header_if_needed();
                if (esp_timer_get_time() - s_last_im948_diag_us >= 50000) {
                    sensor_raw_snapshot_t snapshot = { 0 };
                    if (service_sensor_sampler_get_latest(&snapshot) == ESP_OK && snapshot.valid && snapshot.im948.valid) {
                        printf("%llu,%.6f,%.6f,%.6f,%.6f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                               (unsigned long long) snapshot.im948.timestamp_us,
                               snapshot.im948.quat_wxyz[0],
                               snapshot.im948.quat_wxyz[1],
                               snapshot.im948.quat_wxyz[2],
                               snapshot.im948.quat_wxyz[3],
                               snapshot.im948.euler_deg.x,
                               snapshot.im948.euler_deg.y,
                               snapshot.im948.euler_deg.z,
                               snapshot.im948.accel_mps2.x,
                               snapshot.im948.accel_mps2.y,
                               snapshot.im948.accel_mps2.z,
                               snapshot.im948.gyro_dps.x,
                               snapshot.im948.gyro_dps.y,
                               snapshot.im948.gyro_dps.z);
                    }
                    s_last_im948_diag_us = esp_timer_get_time();
                }
#endif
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
