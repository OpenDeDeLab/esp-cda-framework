#include "hal_interface.h"

#include <string.h>

#include "driver_im948.h"
#include "driver/spi_master.h"
#include "driver_icm42688.h"
#include "driver_xv7011.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "HAL_ESP32_SENSOR";

static bool s_sensor_bus_initialized;
static bool s_icm_initialized;
static bool s_xv7011_initialized;
static bool s_im948_initialized;

esp_err_t hal_sensor_bus_init(void)
{
    if (s_sensor_bus_initialized) {
        return ESP_OK;
    }

    spi_bus_config_t bus_cfg = {
        .mosi_io_num = CONFIG_HAL_ESP32_SENSOR_SPI_MOSI_GPIO,
        .miso_io_num = CONFIG_HAL_ESP32_SENSOR_SPI_MISO_GPIO,
        .sclk_io_num = CONFIG_HAL_ESP32_SENSOR_SPI_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };

    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_DISABLED), TAG, "spi bus init failed");
    s_sensor_bus_initialized = true;
    return ESP_OK;
}

esp_err_t hal_icm42688_init(void)
{
    if (s_icm_initialized) {
        return ESP_OK;
    }

    driver_icm42688_config_t config = {
        .host = SPI2_HOST,
        .sck_gpio = CONFIG_HAL_ESP32_SENSOR_SPI_SCK_GPIO,
        .miso_gpio = CONFIG_HAL_ESP32_SENSOR_SPI_MISO_GPIO,
        .mosi_gpio = CONFIG_HAL_ESP32_SENSOR_SPI_MOSI_GPIO,
        .cs_gpio = CONFIG_HAL_ESP32_ICM42688_CS_GPIO,
        .clock_hz = 1000000,
    };

    ESP_RETURN_ON_ERROR(driver_icm42688_init(&config), TAG, "icm init failed");
    s_icm_initialized = true;
    return ESP_OK;
}

esp_err_t hal_imu_init(void)
{
    if (s_im948_initialized) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(driver_im948_init(CONFIG_HAL_ESP32_IM948_TX_GPIO, CONFIG_HAL_ESP32_IM948_RX_GPIO),
                        TAG, "im948 init failed");
    s_im948_initialized = true;
    return ESP_OK;
}

esp_err_t hal_imu_update(void)
{
    return driver_im948_update();
}

esp_err_t hal_imu_get_sample(im948_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return driver_im948_get_sample(out_sample);
}

esp_err_t hal_imu_request_device_status(void)
{
    return driver_im948_request_device_status();
}

esp_err_t hal_imu_request_baudrate(void)
{
    return driver_im948_request_baudrate();
}

esp_err_t hal_imu_get_device_status(im948_device_status_t *out_status)
{
    if (out_status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return driver_im948_get_device_status(out_status);
}

esp_err_t hal_xv7011_init(void)
{
    if (s_xv7011_initialized) {
        return ESP_OK;
    }

    driver_xv7011_config_t config = {
        .host = SPI2_HOST,
        .sck_gpio = CONFIG_HAL_ESP32_SENSOR_SPI_SCK_GPIO,
        .miso_gpio = CONFIG_HAL_ESP32_SENSOR_SPI_MISO_GPIO,
        .mosi_gpio = CONFIG_HAL_ESP32_SENSOR_SPI_MOSI_GPIO,
        .cs_gpio = CONFIG_HAL_ESP32_XV7011_CS_GPIO,
        .clock_hz = 1000000,
    };

    ESP_RETURN_ON_ERROR(driver_xv7011_init(&config), TAG, "xv7011 init failed");
    s_xv7011_initialized = true;
    return ESP_OK;
}

esp_err_t hal_icm42688_read_raw(icm42688_raw_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return driver_icm42688_read_raw(out_sample);
}

esp_err_t hal_icm42688_convert_raw(const icm42688_raw_sample_t *raw_sample,
                                   icm42688_engineering_sample_t *out_sample)
{
    return driver_icm42688_convert_raw(raw_sample, out_sample);
}

esp_err_t hal_xv7011_read_raw(xv7011_raw_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return driver_xv7011_read_raw(out_sample);
}
