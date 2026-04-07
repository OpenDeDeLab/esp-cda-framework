#include "service_sensor_sampler.h"

#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal_interface.h"

#if !defined(CONFIG_IDF_TARGET_LINUX)
#include "driver/gptimer.h"
#endif

static const char *TAG = "SENSOR_SAMPLER";
static const int64_t SENSOR_SAMPLE_PERIOD_US = 4000;  // 250 Hz

static uint64_t get_time_us(void)
{
#if defined(CONFIG_IDF_TARGET_LINUX)
    return (uint64_t) xTaskGetTickCount() * (uint64_t) portTICK_PERIOD_MS * 1000ULL;
#else
    return (uint64_t) esp_timer_get_time();
#endif
}

static sensor_raw_snapshot_t s_latest_snapshot;
static SemaphoreHandle_t s_latest_mutex;
static TaskHandle_t s_sampler_task;
static bool s_sampler_initialized;
#if !defined(CONFIG_IDF_TARGET_LINUX)
static gptimer_handle_t s_sampler_timer;
static bool sensor_sampler_alarm_cb(gptimer_handle_t timer,
                                    const gptimer_alarm_event_data_t *edata,
                                    void *user_ctx)
{
    (void) timer;
    (void) edata;
    TaskHandle_t task = (TaskHandle_t) user_ctx;
    BaseType_t high_task_wakeup = pdFALSE;
    if (task != NULL) {
        vTaskNotifyGiveFromISR(task, &high_task_wakeup);
    }
    return high_task_wakeup == pdTRUE;
}
#endif

static void sensor_sampler_task(void *arg)
{
    (void) arg;

    while (1) {
#if defined(CONFIG_IDF_TARGET_LINUX)
        vTaskDelay(pdMS_TO_TICKS(10));
#else
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#endif

        sensor_raw_snapshot_t snapshot = {0};
        snapshot.snapshot_time_us = get_time_us();

        hal_imu_update();
        if (hal_imu_get_sample(&snapshot.im948) != ESP_OK) {
            memset(&snapshot.im948, 0, sizeof(snapshot.im948));
        }

        bool icm_ok = false;
        bool xv_ok = false;

        if (hal_icm42688_read_raw(&snapshot.icm42688) == ESP_OK) {
            hal_icm42688_convert_raw(&snapshot.icm42688, &snapshot.icm42688_eng);
            icm_ok = true;
        }

        if (hal_xv7011_read_raw(&snapshot.xv7011) == ESP_OK) {
            xv_ok = true;
        }

        if (icm_ok && xv_ok) {
            snapshot.valid = snapshot.icm42688.valid && snapshot.xv7011.valid;
        }

        if (snapshot.im948.valid) {
            snapshot.valid = snapshot.valid || snapshot.im948.valid;
        }

        if (xSemaphoreTake(s_latest_mutex, portMAX_DELAY) == pdTRUE) {
            s_latest_snapshot = snapshot;
            xSemaphoreGive(s_latest_mutex);
        }

    }
}

esp_err_t service_sensor_sampler_init(void)
{
    if (s_sampler_initialized) {
        return ESP_OK;
    }

    s_latest_mutex = xSemaphoreCreateMutex();
    if (s_latest_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memset(&s_latest_snapshot, 0, sizeof(s_latest_snapshot));
    s_sampler_initialized = true;
    return ESP_OK;
}

esp_err_t service_sensor_sampler_start(void)
{
    if (!s_sampler_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (s_sampler_task != NULL) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(hal_sensor_bus_init(), TAG, "sensor bus init failed");
    ESP_RETURN_ON_ERROR(hal_icm42688_init(), TAG, "icm42688 init failed");
    ESP_RETURN_ON_ERROR(hal_xv7011_init(), TAG, "xv7011 init failed");
    ESP_RETURN_ON_ERROR(hal_imu_init(), TAG, "im948 init failed");

    BaseType_t ret = xTaskCreate(
        sensor_sampler_task,
        "sensor_sampler",
        4096,
        NULL,
        6,
        &s_sampler_task);

    if (ret != pdPASS) {
        s_sampler_task = NULL;
        return ESP_FAIL;
    }

#if !defined(CONFIG_IDF_TARGET_LINUX)
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000,
    };
    ESP_RETURN_ON_ERROR(gptimer_new_timer(&timer_config, &s_sampler_timer), TAG, "gptimer create failed");

    gptimer_event_callbacks_t callbacks = {
        .on_alarm = sensor_sampler_alarm_cb,
    };
    ESP_RETURN_ON_ERROR(gptimer_register_event_callbacks(s_sampler_timer, &callbacks, s_sampler_task), TAG,
                        "gptimer callback register failed");

    gptimer_alarm_config_t alarm_config = {
        .reload_count = 0,
        .alarm_count = SENSOR_SAMPLE_PERIOD_US,
        .flags.auto_reload_on_alarm = true,
    };
    ESP_RETURN_ON_ERROR(gptimer_set_alarm_action(s_sampler_timer, &alarm_config), TAG, "gptimer alarm set failed");
    ESP_RETURN_ON_ERROR(gptimer_enable(s_sampler_timer), TAG, "gptimer enable failed");
    ESP_RETURN_ON_ERROR(gptimer_start(s_sampler_timer), TAG, "gptimer start failed");
#endif

    return ESP_OK;
}

esp_err_t service_sensor_sampler_get_latest(sensor_raw_snapshot_t *out_snapshot)
{
    if (out_snapshot == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_sampler_initialized || s_latest_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_latest_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }

    *out_snapshot = s_latest_snapshot;
    xSemaphoreGive(s_latest_mutex);
    return ESP_OK;
}
