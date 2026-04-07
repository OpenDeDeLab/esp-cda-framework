#include "hal_interface.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static uint64_t get_time_us(void)
{
    return (uint64_t) xTaskGetTickCount() * (uint64_t) portTICK_PERIOD_MS * 1000ULL;
}

esp_err_t hal_sensor_bus_init(void)
{
    return ESP_OK;
}

esp_err_t hal_icm42688_init(void)
{
    return ESP_OK;
}

esp_err_t hal_xv7011_init(void)
{
    return ESP_OK;
}

esp_err_t hal_imu_init(void)
{
    return ESP_OK;
}

esp_err_t hal_imu_update(void)
{
    return ESP_OK;
}

esp_err_t hal_imu_get_sample(im948_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->quat_wxyz[0] = 1.0f;
    out_sample->euler_deg.x = 1.0f;
    out_sample->euler_deg.y = 2.0f;
    out_sample->euler_deg.z = 3.0f;
    out_sample->accel_mps2.z = 9.8f;
    out_sample->timestamp_us = get_time_us();
    out_sample->valid = true;
    return ESP_OK;
}

esp_err_t hal_imu_request_device_status(void)
{
    return ESP_OK;
}

esp_err_t hal_imu_request_baudrate(void)
{
    return ESP_OK;
}

esp_err_t hal_imu_get_device_status(im948_device_status_t *out_status)
{
    if (out_status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_status, 0, sizeof(*out_status));
    out_status->current_baud_code = 1;
    out_status->current_baud_rate = 115200;
    out_status->report_hz = 30;
    out_status->report_tag = 0x0066;
    out_status->gyro_filter = 2;
    out_status->accel_filter = 4;
    out_status->mag_filter = 9;
    out_status->imu_on = true;
    out_status->auto_report_on = true;
    out_status->timestamp_us = get_time_us();
    out_status->valid = true;
    return ESP_OK;
}

esp_err_t hal_icm42688_read_raw(icm42688_raw_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->temperature_raw = 0;
    out_sample->accel_raw.z = 8192;
    out_sample->gyro_raw.z = 3277;
    out_sample->timestamp_us = get_time_us();
    out_sample->valid = true;
    return ESP_OK;
}

esp_err_t hal_icm42688_convert_raw(const icm42688_raw_sample_t *raw_sample,
                                   icm42688_engineering_sample_t *out_sample)
{
    if (raw_sample == NULL || out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->temperature_c = ((float) raw_sample->temperature_raw / 132.48f) + 25.0f;
    out_sample->accel_mps2.z = ((float) raw_sample->accel_raw.z) * (4000.0f / 32768.0f) * (9.80665f / 1000.0f);
    out_sample->gyro_dps.z = ((float) raw_sample->gyro_raw.z) * (1000.0f / 32768.0f);
    out_sample->timestamp_us = raw_sample->timestamp_us;
    out_sample->valid = raw_sample->valid;
    return ESP_OK;
}

esp_err_t hal_xv7011_read_raw(xv7011_raw_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->gyro_z_raw = 1234;
    out_sample->timestamp_us = get_time_us();
    out_sample->valid = true;
    return ESP_OK;
}
