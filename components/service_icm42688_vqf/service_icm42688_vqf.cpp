#include "service_icm42688_vqf.h"

#include <cmath>
#include <cstring>
#include <new>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal_interface.h"
#include "vqf.hpp"

#if !defined(CONFIG_IDF_TARGET_LINUX)
#include "driver/gptimer.h"
#endif

namespace {

constexpr const char *kTag = "ICM42688_VQF";
constexpr double kSamplePeriodS = 0.004;
#if !defined(CONFIG_IDF_TARGET_LINUX)
constexpr int64_t kSamplePeriodUs = 4000;
#endif
constexpr double kDegToRad = 0.017453292519943295;
constexpr double kRadToDeg = 57.29577951308232;

SemaphoreHandle_t g_latest_mutex = nullptr;
TaskHandle_t g_vqf_task = nullptr;
bool g_service_initialized = false;
bool g_service_started = false;
uint64_t g_prev_sample_timestamp_us = 0;
uint32_t g_overrun_count = 0;
icm42688_vqf_sample_t g_latest_sample = {};
VQF *g_vqf = nullptr;

#if !defined(CONFIG_IDF_TARGET_LINUX)
gptimer_handle_t g_timer = nullptr;

bool icm_vqf_alarm_cb(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx)
{
    (void) timer;
    (void) edata;
    TaskHandle_t task = static_cast<TaskHandle_t>(user_ctx);
    BaseType_t high_task_wakeup = pdFALSE;
    if (task != nullptr) {
        vTaskNotifyGiveFromISR(task, &high_task_wakeup);
    }
    return high_task_wakeup == pdTRUE;
}
#endif

uint64_t get_time_us()
{
#if defined(CONFIG_IDF_TARGET_LINUX)
    return static_cast<uint64_t>(xTaskGetTickCount()) * static_cast<uint64_t>(portTICK_PERIOD_MS) * 1000ULL;
#else
    return static_cast<uint64_t>(esp_timer_get_time());
#endif
}

vec3_f_t quat_wxyz_to_euler_deg_zyx(const double q[4])
{
    const double w = q[0];
    const double x = q[1];
    const double y = q[2];
    const double z = q[3];

    const double sinr_cosp = 2.0 * (w * x + y * z);
    const double cosr_cosp = 1.0 - 2.0 * (x * x + y * y);
    const double roll = std::atan2(sinr_cosp, cosr_cosp);

    const double sinp = 2.0 * (w * y - z * x);
    double pitch = 0.0;
    if (std::fabs(sinp) >= 1.0) {
        pitch = std::copysign(M_PI / 2.0, sinp);
    } else {
        pitch = std::asin(sinp);
    }

    const double siny_cosp = 2.0 * (w * z + x * y);
    const double cosy_cosp = 1.0 - 2.0 * (y * y + z * z);
    const double yaw = std::atan2(siny_cosp, cosy_cosp);

    vec3_f_t out = {};
    out.x = static_cast<float>(roll * kRadToDeg);
    out.y = static_cast<float>(pitch * kRadToDeg);
    out.z = static_cast<float>(yaw * kRadToDeg);
    return out;
}

float accel_norm(const vec3_f_t &acc)
{
    return std::sqrt(acc.x * acc.x + acc.y * acc.y + acc.z * acc.z);
}

void icm_vqf_task(void *arg)
{
    (void) arg;

    while (true) {
#if defined(CONFIG_IDF_TARGET_LINUX)
        vTaskDelay(pdMS_TO_TICKS(10));
#else
        uint32_t notifications = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (notifications > 1) {
            g_overrun_count += (notifications - 1);
        }
#endif

        icm42688_raw_sample_t raw = {};
        icm42688_engineering_sample_t eng = {};
        if (hal_icm42688_read_raw(&raw) != ESP_OK) {
            continue;
        }
        if (hal_icm42688_convert_raw(&raw, &eng) != ESP_OK) {
            continue;
        }
        (void) service_icm42688_vqf_process_sample(&eng);
    }
}

}  // namespace

extern "C" esp_err_t service_icm42688_vqf_init(void)
{
    if (g_service_initialized) {
        return ESP_OK;
    }

    g_latest_mutex = xSemaphoreCreateMutex();
    if (g_latest_mutex == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    g_vqf = new (std::nothrow) VQF(kSamplePeriodS);
    if (g_vqf == nullptr) {
        vSemaphoreDelete(g_latest_mutex);
        g_latest_mutex = nullptr;
        return ESP_ERR_NO_MEM;
    }

    std::memset(&g_latest_sample, 0, sizeof(g_latest_sample));
    g_prev_sample_timestamp_us = 0;
    g_overrun_count = 0;
    g_service_initialized = true;
    return ESP_OK;
}

extern "C" esp_err_t service_icm42688_vqf_process_sample(const icm42688_engineering_sample_t *sample)
{
    if (sample == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!g_service_initialized || g_vqf == nullptr || g_latest_mutex == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!sample->valid) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint64_t start_us = get_time_us();

    double gyr[3] = {
        static_cast<double>(sample->gyro_dps.x) * kDegToRad,
        static_cast<double>(sample->gyro_dps.y) * kDegToRad,
        static_cast<double>(sample->gyro_dps.z) * kDegToRad,
    };
    double acc[3] = {
        static_cast<double>(sample->accel_mps2.x),
        static_cast<double>(sample->accel_mps2.y),
        static_cast<double>(sample->accel_mps2.z),
    };

    g_vqf->update(gyr, acc);

    double quat[4] = {0.0, 0.0, 0.0, 0.0};
    double bias[3] = {0.0, 0.0, 0.0};
    g_vqf->getQuat6D(quat);
    g_vqf->getBiasEstimate(bias);

    icm42688_vqf_sample_t out = {};
    out.quat6d_wxyz[0] = static_cast<float>(quat[0]);
    out.quat6d_wxyz[1] = static_cast<float>(quat[1]);
    out.quat6d_wxyz[2] = static_cast<float>(quat[2]);
    out.quat6d_wxyz[3] = static_cast<float>(quat[3]);
    out.euler_deg = quat_wxyz_to_euler_deg_zyx(quat);
    out.gyro_radps.x = static_cast<float>(gyr[0]);
    out.gyro_radps.y = static_cast<float>(gyr[1]);
    out.gyro_radps.z = static_cast<float>(gyr[2]);
    out.accel_mps2 = sample->accel_mps2;
    out.acc_norm = accel_norm(sample->accel_mps2);
    out.dt_s = g_prev_sample_timestamp_us == 0
                   ? static_cast<float>(kSamplePeriodS)
                   : static_cast<float>((sample->timestamp_us - g_prev_sample_timestamp_us) / 1000000.0);
    out.bias_radps[0] = static_cast<float>(bias[0]);
    out.bias_radps[1] = static_cast<float>(bias[1]);
    out.bias_radps[2] = static_cast<float>(bias[2]);
    out.bias_z_dps = static_cast<float>(bias[2] * kRadToDeg);
    out.sample_timestamp_us = sample->timestamp_us;
    out.update_duration_us = get_time_us() - start_us;
    out.overrun_count = g_overrun_count;
    out.rest_detected = g_vqf->getRestDetected();
    out.valid = true;

    if (xSemaphoreTake(g_latest_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    g_latest_sample = out;
    g_prev_sample_timestamp_us = sample->timestamp_us;
    xSemaphoreGive(g_latest_mutex);
    return ESP_OK;
}

extern "C" esp_err_t service_icm42688_vqf_start(void)
{
    if (!g_service_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (g_service_started) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(hal_sensor_bus_init(), kTag, "sensor bus init failed");
    ESP_RETURN_ON_ERROR(hal_icm42688_init(), kTag, "icm42688 init failed");

    BaseType_t ret = xTaskCreate(icm_vqf_task, "icm_vqf", 6144, nullptr, 6, &g_vqf_task);
    if (ret != pdPASS) {
        g_vqf_task = nullptr;
        return ESP_FAIL;
    }

#if !defined(CONFIG_IDF_TARGET_LINUX)
    gptimer_config_t timer_config = {};
    timer_config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    timer_config.direction = GPTIMER_COUNT_UP;
    timer_config.resolution_hz = 1000000;
    timer_config.intr_priority = 0;
    timer_config.flags.intr_shared = 0;
    timer_config.flags.allow_pd = 0;
    ESP_RETURN_ON_ERROR(gptimer_new_timer(&timer_config, &g_timer), kTag, "gptimer create failed");

    gptimer_event_callbacks_t callbacks = {
        .on_alarm = icm_vqf_alarm_cb,
    };
    ESP_RETURN_ON_ERROR(gptimer_register_event_callbacks(g_timer, &callbacks, g_vqf_task), kTag,
                        "gptimer callback register failed");

    gptimer_alarm_config_t alarm_config = {};
    alarm_config.reload_count = 0;
    alarm_config.alarm_count = kSamplePeriodUs;
    alarm_config.flags.auto_reload_on_alarm = true;
    ESP_RETURN_ON_ERROR(gptimer_set_alarm_action(g_timer, &alarm_config), kTag, "gptimer alarm set failed");
    ESP_RETURN_ON_ERROR(gptimer_enable(g_timer), kTag, "gptimer enable failed");
    ESP_RETURN_ON_ERROR(gptimer_start(g_timer), kTag, "gptimer start failed");
#endif

    g_service_started = true;
    return ESP_OK;
}

extern "C" esp_err_t service_icm42688_vqf_get_latest(icm42688_vqf_sample_t *out_sample)
{
    if (out_sample == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!g_service_initialized || g_latest_mutex == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(g_latest_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    *out_sample = g_latest_sample;
    xSemaphoreGive(g_latest_mutex);
    return out_sample->valid ? ESP_OK : ESP_ERR_NOT_FOUND;
}
