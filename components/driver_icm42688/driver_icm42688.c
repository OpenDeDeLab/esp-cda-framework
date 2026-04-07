#include "driver_icm42688.h"

#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "DRIVER_ICM42688";

static const uint8_t REG_DEVICE_CONFIG = 0x11;
static const uint8_t REG_TEMP_DATA1 = 0x1D;
static const uint8_t REG_PWR_MGMT0 = 0x4E;
static const uint8_t REG_GYRO_CONFIG0 = 0x4F;
static const uint8_t REG_ACCEL_CONFIG0 = 0x50;
static const uint8_t REG_WHO_AM_I = 0x75;
static const uint8_t REG_BANK_SEL = 0x76;
static const uint8_t EXPECTED_WHO_AM_I = 0x47;
static const float ICM42688_ACCEL_SENSITIVITY_MG_PER_LSB = 4000.0f / 32768.0f;
static const float ICM42688_GYRO_SENSITIVITY_DPS_PER_LSB = 1000.0f / 32768.0f;
static const float ICM42688_MG_TO_MPS2 = 9.80665f / 1000.0f;
// VQF will update at 250 Hz, but the ICM42688 stays at 500 Hz ODR so every 4 ms read sees a fresh sample.
static const uint8_t ICM42688_ACCEL_ODR_500HZ = 0x0F;
static const uint8_t ICM42688_GYRO_ODR_500HZ = 0x0F;

static spi_device_handle_t s_icm_dev;
static bool s_icm_initialized;

static esp_err_t icm_transfer_bytes(const uint8_t *tx_data, uint8_t *rx_data, size_t size)
{
    if (s_icm_dev == NULL || tx_data == NULL || size == 0 || size > 32) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_transaction_t t = {
        .length = size * 8,
        .tx_buffer = tx_data,
        .rx_buffer = rx_data,
    };

    return spi_device_transmit(s_icm_dev, &t);
}

static esp_err_t icm_read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    if (data == NULL || len == 0 || len > 31) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t tx_data[32] = {0};
    uint8_t rx_data[32] = {0};
    tx_data[0] = reg | 0x80;

    esp_err_t err = icm_transfer_bytes(tx_data, rx_data, len + 1);
    if (err != ESP_OK) {
        return err;
    }

    memcpy(data, &rx_data[1], len);
    return ESP_OK;
}

static esp_err_t icm_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t tx_data[2] = {reg, value};
    return icm_transfer_bytes(tx_data, NULL, sizeof(tx_data));
}

static esp_err_t icm_configure_default_registers(void)
{
    ESP_RETURN_ON_ERROR(icm_write_reg(REG_BANK_SEL, 0x00), TAG, "set bank 0 failed");
    ESP_RETURN_ON_ERROR(icm_write_reg(REG_DEVICE_CONFIG, 0x01), TAG, "device reset failed");
    vTaskDelay(pdMS_TO_TICKS(100));

    uint8_t who_am_i = 0;
    ESP_RETURN_ON_ERROR(icm_read_regs(REG_WHO_AM_I, &who_am_i, 1), TAG, "who am i read failed");
    if (who_am_i != EXPECTED_WHO_AM_I) {
        ESP_LOGE(TAG, "unexpected who am i: 0x%02x", who_am_i);
        return ESP_ERR_INVALID_RESPONSE;
    }

    ESP_RETURN_ON_ERROR(icm_write_reg(REG_BANK_SEL, 0x00), TAG, "set bank 0 failed");
    ESP_RETURN_ON_ERROR(icm_write_reg(REG_ACCEL_CONFIG0, (0x02u << 5) | ICM42688_ACCEL_ODR_500HZ), TAG, "accel config failed");
    ESP_RETURN_ON_ERROR(icm_write_reg(REG_GYRO_CONFIG0, (0x01u << 5) | ICM42688_GYRO_ODR_500HZ), TAG, "gyro config failed");

    uint8_t pwr_mgmt0 = 0;
    ESP_RETURN_ON_ERROR(icm_read_regs(REG_PWR_MGMT0, &pwr_mgmt0, 1), TAG, "pwr read failed");
    pwr_mgmt0 &= (uint8_t) ~(1u << 5);
    pwr_mgmt0 |= (uint8_t) (3u << 2);
    pwr_mgmt0 |= 3u;
    ESP_RETURN_ON_ERROR(icm_write_reg(REG_PWR_MGMT0, pwr_mgmt0), TAG, "pwr write failed");
    vTaskDelay(pdMS_TO_TICKS(1));

    return ESP_OK;
}

esp_err_t driver_icm42688_init(const driver_icm42688_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_icm_initialized) {
        return ESP_OK;
    }

    spi_device_interface_config_t dev_cfg = {
        .mode = 3,
        .clock_speed_hz = config->clock_hz,
        .spics_io_num = config->cs_gpio,
        .queue_size = 1,
    };

    ESP_RETURN_ON_ERROR(spi_bus_add_device(config->host, &dev_cfg, &s_icm_dev), TAG, "add device failed");
    esp_err_t err = icm_configure_default_registers();
    if (err != ESP_OK) {
        spi_bus_remove_device(s_icm_dev);
        s_icm_dev = NULL;
        return err;
    }

    s_icm_initialized = true;
    return ESP_OK;
}

esp_err_t driver_icm42688_read_raw(icm42688_raw_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_icm_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t buffer[14] = {0};
    ESP_RETURN_ON_ERROR(icm_read_regs(REG_TEMP_DATA1, buffer, sizeof(buffer)), TAG, "burst read failed");

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->temperature_raw = (int16_t) (((uint16_t) buffer[0] << 8) | buffer[1]);
    out_sample->accel_raw.x = (int16_t) (((uint16_t) buffer[2] << 8) | buffer[3]);
    out_sample->accel_raw.y = (int16_t) (((uint16_t) buffer[4] << 8) | buffer[5]);
    out_sample->accel_raw.z = (int16_t) (((uint16_t) buffer[6] << 8) | buffer[7]);
    out_sample->gyro_raw.x = (int16_t) (((uint16_t) buffer[8] << 8) | buffer[9]);
    out_sample->gyro_raw.y = (int16_t) (((uint16_t) buffer[10] << 8) | buffer[11]);
    out_sample->gyro_raw.z = (int16_t) (((uint16_t) buffer[12] << 8) | buffer[13]);
    out_sample->timestamp_us = esp_timer_get_time();
    out_sample->valid = true;

    return ESP_OK;
}

esp_err_t driver_icm42688_convert_raw(const icm42688_raw_sample_t *raw_sample,
                                      icm42688_engineering_sample_t *out_sample)
{
    if (raw_sample == NULL || out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->temperature_c = ((float) raw_sample->temperature_raw / 132.48f) + 25.0f;
    out_sample->accel_mps2.x = (float) raw_sample->accel_raw.x * ICM42688_ACCEL_SENSITIVITY_MG_PER_LSB * ICM42688_MG_TO_MPS2;
    out_sample->accel_mps2.y = (float) raw_sample->accel_raw.y * ICM42688_ACCEL_SENSITIVITY_MG_PER_LSB * ICM42688_MG_TO_MPS2;
    out_sample->accel_mps2.z = (float) raw_sample->accel_raw.z * ICM42688_ACCEL_SENSITIVITY_MG_PER_LSB * ICM42688_MG_TO_MPS2;
    out_sample->gyro_dps.x = (float) raw_sample->gyro_raw.x * ICM42688_GYRO_SENSITIVITY_DPS_PER_LSB;
    out_sample->gyro_dps.y = (float) raw_sample->gyro_raw.y * ICM42688_GYRO_SENSITIVITY_DPS_PER_LSB;
    out_sample->gyro_dps.z = (float) raw_sample->gyro_raw.z * ICM42688_GYRO_SENSITIVITY_DPS_PER_LSB;
    out_sample->timestamp_us = raw_sample->timestamp_us;
    out_sample->valid = raw_sample->valid;
    return ESP_OK;
}
