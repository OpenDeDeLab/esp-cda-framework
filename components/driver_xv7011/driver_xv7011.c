#include "driver_xv7011.h"

#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "DRIVER_XV7011";

static const uint8_t REG_GYRO_SW_RST = 0x09;
static const uint8_t REG_GYRO_DAT_ACCON = 0x0A;
static const uint8_t REG_GYRO_OUT_CTL1 = 0x0B;
static const uint8_t REG_GYRO_DSP_CTL2 = 0x02;
static const uint8_t REG_GYRO_DSP_CTL3 = 0x03;
static const uint8_t REG_GYRO_SLP_OUT = 0x06;
static const uint8_t REG_GYRO_IF_CTL = 0x1F;
static const double XV7011_SCALE_FACTOR_24BIT = 17920.0;

static spi_device_handle_t s_xv7011_dev;
static bool s_xv7011_initialized;

static esp_err_t xv7011_transfer_bytes(const uint8_t *tx_data, uint8_t *rx_data, size_t size)
{
    if (s_xv7011_dev == NULL || tx_data == NULL || size == 0 || size > 8) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_transaction_t t = {
        .length = size * 8,
        .tx_buffer = tx_data,
        .rx_buffer = rx_data,
    };

    return spi_device_transmit(s_xv7011_dev, &t);
}

static esp_err_t xv7011_write_cmd(uint8_t reg)
{
    uint8_t tx_data[1] = {reg};
    return xv7011_transfer_bytes(tx_data, NULL, sizeof(tx_data));
}

static esp_err_t xv7011_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t tx_data[2] = {reg, value};
    return xv7011_transfer_bytes(tx_data, NULL, sizeof(tx_data));
}

static esp_err_t xv7011_read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    if (data == NULL || len == 0 || len > 7) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t tx_data[8] = {0};
    uint8_t rx_data[8] = {0};
    tx_data[0] = reg | 0x80;

    esp_err_t err = xv7011_transfer_bytes(tx_data, rx_data, len + 1);
    if (err != ESP_OK) {
        return err;
    }

    memcpy(data, &rx_data[1], len);
    return ESP_OK;
}

static esp_err_t xv7011_configure_default_registers(void)
{
    vTaskDelay(pdMS_TO_TICKS(2));
    ESP_RETURN_ON_ERROR(xv7011_write_cmd(REG_GYRO_SW_RST), TAG, "software reset failed");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(xv7011_write_reg(REG_GYRO_IF_CTL, 0x00), TAG, "if ctl failed");
    ESP_RETURN_ON_ERROR(xv7011_write_reg(REG_GYRO_DSP_CTL2, 0x20), TAG, "dsp ctl2 failed");
    ESP_RETURN_ON_ERROR(xv7011_write_reg(REG_GYRO_DSP_CTL3, 0x01), TAG, "dsp ctl3 failed");
    ESP_RETURN_ON_ERROR(xv7011_write_reg(REG_GYRO_OUT_CTL1, 0x05), TAG, "out ctl1 failed");
    ESP_RETURN_ON_ERROR(xv7011_write_cmd(REG_GYRO_SLP_OUT), TAG, "sleep out failed");
    vTaskDelay(pdMS_TO_TICKS(10));
    return ESP_OK;
}

esp_err_t driver_xv7011_init(const driver_xv7011_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_xv7011_initialized) {
        return ESP_OK;
    }

    spi_device_interface_config_t dev_cfg = {
        .mode = 0,
        .clock_speed_hz = config->clock_hz,
        .spics_io_num = config->cs_gpio,
        .queue_size = 1,
    };

    ESP_RETURN_ON_ERROR(spi_bus_add_device(config->host, &dev_cfg, &s_xv7011_dev), TAG, "add device failed");
    esp_err_t err = xv7011_configure_default_registers();
    if (err != ESP_OK) {
        spi_bus_remove_device(s_xv7011_dev);
        s_xv7011_dev = NULL;
        return err;
    }

    s_xv7011_initialized = true;
    return ESP_OK;
}

esp_err_t driver_xv7011_read_raw(xv7011_raw_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_xv7011_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t buffer[3] = {0};
    ESP_RETURN_ON_ERROR(xv7011_read_regs(REG_GYRO_DAT_ACCON, buffer, sizeof(buffer)), TAG, "read raw failed");

    int32_t raw = ((int32_t) buffer[0] << 16) | ((int32_t) buffer[1] << 8) | buffer[2];
    if (raw & 0x800000) {
        raw |= 0xFF000000;
    }

    memset(out_sample, 0, sizeof(*out_sample));
    out_sample->gyro_z_raw = raw;
    out_sample->timestamp_us = esp_timer_get_time();
    out_sample->valid = true;

    return ESP_OK;
}

double driver_xv7011_raw_to_dps(int32_t raw_gyro_z)
{
    return raw_gyro_z / XV7011_SCALE_FACTOR_24BIT;
}
