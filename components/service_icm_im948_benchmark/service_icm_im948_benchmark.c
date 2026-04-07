#include "service_icm_im948_benchmark.h"

#include <string.h>
#if defined(CONFIG_IDF_TARGET_LINUX)
#include <unistd.h>
#else
#include "driver/usb_serial_jtag.h"
#endif
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal_interface.h"

#if !defined(CONFIG_IDF_TARGET_LINUX)
#include "driver/gptimer.h"
#endif

static const char *TAG = "ICM_IM948_BENCH";
static const int64_t BENCHMARK_SAMPLE_PERIOD_US = 2000;  // 500 Hz
static const size_t BENCHMARK_PACKET_QUEUE_LEN = 256;
#define BENCHMARK_WRITE_BATCH_PACKETS 32

static SemaphoreHandle_t s_latest_mutex;
static TaskHandle_t s_benchmark_task;
static TaskHandle_t s_dump_task;
static QueueHandle_t s_packet_queue;
static bool s_initialized;
static bool s_started;
static uint32_t s_overrun_count;
static uint32_t s_drop_count;
static icm_im948_benchmark_sample_t s_latest_sample;

typedef struct __attribute__((packed)) {
    char magic[4];
    uint64_t capture_t_us;
    uint64_t icm_t_us;
    float icm_gx;
    float icm_gy;
    float icm_gz;
    float icm_ax;
    float icm_ay;
    float icm_az;
    uint64_t im948_t_us;
    float im948_qw;
    float im948_qx;
    float im948_qy;
    float im948_qz;
    uint32_t overrun_count;
    uint32_t crc32;
} benchmark_packet_t;

#if !defined(CONFIG_IDF_TARGET_LINUX)
static gptimer_handle_t s_timer;

static bool benchmark_alarm_cb(gptimer_handle_t timer,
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

static uint64_t get_time_us(void)
{
#if defined(CONFIG_IDF_TARGET_LINUX)
    return (uint64_t) xTaskGetTickCount() * (uint64_t) portTICK_PERIOD_MS * 1000ULL;
#else
    return (uint64_t) esp_timer_get_time();
#endif
}

static esp_err_t write_all_usb_serial_jtag(const void *data, size_t len)
{
    const uint8_t *ptr = (const uint8_t *) data;
    size_t remaining = len;
    while (remaining > 0) {
#if defined(CONFIG_IDF_TARGET_LINUX)
        ssize_t written = write(STDOUT_FILENO, ptr, remaining);
#else
        int written = usb_serial_jtag_write_bytes(ptr, remaining, portMAX_DELAY);
#endif
        if (written <= 0) {
            return ESP_FAIL;
        }
        ptr += written;
        remaining -= (size_t) written;
    }
    return ESP_OK;
}

static void dump_task(void *arg)
{
    (void) arg;

    benchmark_packet_t batch[BENCHMARK_WRITE_BATCH_PACKETS];
    while (1) {
        if (xQueueReceive(s_packet_queue, &batch[0], portMAX_DELAY) != pdTRUE) {
            continue;
        }

        size_t count = 1;
        while (count < BENCHMARK_WRITE_BATCH_PACKETS &&
               xQueueReceive(s_packet_queue, &batch[count], 0) == pdTRUE) {
            count++;
        }

        if (write_all_usb_serial_jtag(batch, count * sizeof(batch[0])) != ESP_OK) {
            s_drop_count += (uint32_t) count;
        }
    }
}

static void benchmark_task(void *arg)
{
    (void) arg;

    while (1) {
#if defined(CONFIG_IDF_TARGET_LINUX)
        vTaskDelay(pdMS_TO_TICKS(10));
#else
        uint32_t notifications = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (notifications > 1) {
            s_overrun_count += (notifications - 1);
        }
#endif

        icm42688_raw_sample_t raw = {0};
        icm42688_engineering_sample_t icm = {0};
        im948_sample_t im948 = {0};
        icm_im948_benchmark_sample_t sample = {0};

        if (hal_icm42688_read_raw(&raw) != ESP_OK) {
            continue;
        }
        if (hal_icm42688_convert_raw(&raw, &icm) != ESP_OK) {
            continue;
        }

        if (hal_imu_get_sample(&im948) != ESP_OK) {
            memset(&im948, 0, sizeof(im948));
        }

        sample.capture_t_us = get_time_us();
        sample.icm = icm;
        sample.im948 = im948;
        sample.overrun_count = s_overrun_count;
        sample.valid = sample.icm.valid || sample.im948.valid;

        if (xSemaphoreTake(s_latest_mutex, portMAX_DELAY) == pdTRUE) {
            s_latest_sample = sample;
            xSemaphoreGive(s_latest_mutex);
        }

        benchmark_packet_t packet = {
            .magic = {'B', 'M', 'K', '1'},
            .capture_t_us = sample.capture_t_us,
            .icm_t_us = sample.icm.timestamp_us,
            .icm_gx = sample.icm.gyro_dps.x,
            .icm_gy = sample.icm.gyro_dps.y,
            .icm_gz = sample.icm.gyro_dps.z,
            .icm_ax = sample.icm.accel_mps2.x,
            .icm_ay = sample.icm.accel_mps2.y,
            .icm_az = sample.icm.accel_mps2.z,
            .im948_t_us = sample.im948.timestamp_us,
            .im948_qw = sample.im948.quat_wxyz[0],
            .im948_qx = sample.im948.quat_wxyz[1],
            .im948_qy = sample.im948.quat_wxyz[2],
            .im948_qz = sample.im948.quat_wxyz[3],
            .overrun_count = sample.overrun_count,
            .crc32 = 0,
        };
        packet.crc32 = esp_rom_crc32_le(0, (const uint8_t *) &packet,
                                        (uint32_t) (sizeof(packet) - sizeof(packet.crc32)));
        if (s_packet_queue != NULL && xQueueSend(s_packet_queue, &packet, 0) != pdPASS) {
            s_drop_count++;
        }
    }
}

esp_err_t service_icm_im948_benchmark_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_latest_mutex = xSemaphoreCreateMutex();
    if (s_latest_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memset(&s_latest_sample, 0, sizeof(s_latest_sample));
    s_overrun_count = 0;
    s_drop_count = 0;
    s_packet_queue = xQueueCreate(BENCHMARK_PACKET_QUEUE_LEN, sizeof(benchmark_packet_t));
    if (s_packet_queue == NULL) {
        vSemaphoreDelete(s_latest_mutex);
        s_latest_mutex = NULL;
        return ESP_ERR_NO_MEM;
    }
    s_initialized = true;
    return ESP_OK;
}

esp_err_t service_icm_im948_benchmark_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_started) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(hal_sensor_bus_init(), TAG, "sensor bus init failed");
    ESP_RETURN_ON_ERROR(hal_icm42688_init(), TAG, "icm42688 init failed");
    ESP_RETURN_ON_ERROR(hal_imu_init(), TAG, "im948 init failed");
#if !defined(CONFIG_IDF_TARGET_LINUX)
    if (!usb_serial_jtag_is_driver_installed()) {
        usb_serial_jtag_driver_config_t usb_cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
        usb_cfg.tx_buffer_size = 4096;
        usb_cfg.rx_buffer_size = 256;
        ESP_RETURN_ON_ERROR(usb_serial_jtag_driver_install(&usb_cfg), TAG, "usb serial jtag install failed");
    }
#endif

    BaseType_t ret = xTaskCreate(benchmark_task, "icm_im948_bench", 4096, NULL, 6, &s_benchmark_task);
    if (ret != pdPASS) {
        s_benchmark_task = NULL;
        return ESP_FAIL;
    }

    ret = xTaskCreate(dump_task, "bench_dump", 4096, NULL, 5, &s_dump_task);
    if (ret != pdPASS) {
        s_dump_task = NULL;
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
    ESP_RETURN_ON_ERROR(gptimer_new_timer(&timer_config, &s_timer), TAG, "gptimer create failed");

    gptimer_event_callbacks_t callbacks = {
        .on_alarm = benchmark_alarm_cb,
    };
    ESP_RETURN_ON_ERROR(gptimer_register_event_callbacks(s_timer, &callbacks, s_benchmark_task), TAG,
                        "gptimer callback register failed");

    gptimer_alarm_config_t alarm_config = {};
    alarm_config.reload_count = 0;
    alarm_config.alarm_count = BENCHMARK_SAMPLE_PERIOD_US;
    alarm_config.flags.auto_reload_on_alarm = true;
    ESP_RETURN_ON_ERROR(gptimer_set_alarm_action(s_timer, &alarm_config), TAG, "gptimer alarm set failed");
    ESP_RETURN_ON_ERROR(gptimer_enable(s_timer), TAG, "gptimer enable failed");
    ESP_RETURN_ON_ERROR(gptimer_start(s_timer), TAG, "gptimer start failed");
#endif

    s_started = true;
    return ESP_OK;
}

esp_err_t service_icm_im948_benchmark_get_latest(icm_im948_benchmark_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized || s_latest_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_latest_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    *out_sample = s_latest_sample;
    xSemaphoreGive(s_latest_mutex);
    return out_sample->valid ? ESP_OK : ESP_ERR_NOT_FOUND;
}
