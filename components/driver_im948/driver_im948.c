#include "driver_im948.h"

#include <stdlib.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "DRIVER_IM948";

#define IM948_UART_NUM           UART_NUM_1
#define IM948_BOOT_BAUD_RATE     115200
#if CONFIG_APP_USE_IM948_BENCHMARK_SERVICE
#define IM948_TARGET_BAUD_RATE   460800
#define IM948_TARGET_BAUD_CODE   3
#define IM948_REPORT_TAG         0x0066
#else
#define IM948_TARGET_BAUD_RATE   115200
#define IM948_TARGET_BAUD_CODE   1
#define IM948_REPORT_TAG         0x0066
#endif
#define IM948_BUF_SIZE           256
#define IM948_RX_BUFFER_SIZE     4096
#define IM948_EVENT_QUEUE_SIZE   20

#define CMD_PACKET_BEGIN         0x49
#define CMD_PACKET_END           0x4D

#define SCALE_ANGLE              0.0054931640625f
#define SCALE_ACCEL              0.00478515625f
#define SCALE_GYRO               0.06103515625f
#define SCALE_QUAT               0.000030517578125f

static bool s_initialized;
static bool s_has_data;
static bool s_has_status;
static im948_sample_t s_latest_sample;
static im948_device_status_t s_latest_status;

static uint8_t s_packet_state;
static uint8_t s_packet_index;
static uint8_t s_packet_buf[128];
static uint8_t s_checksum;

static QueueHandle_t s_uart_queue;
static TaskHandle_t s_uart_task_handle;

static void send_command(uint8_t *data, int len)
{
    uint8_t buf[80] = {0};
    for (int i = 0; i < 48; i++) {
        buf[i] = 0x00;
    }
    buf[48] = 0xFF;
    buf[49] = 0x00;
    buf[50] = 0xFF;
    buf[51] = CMD_PACKET_BEGIN;
    buf[52] = 255;
    buf[53] = len;
    memcpy(&buf[54], data, len);

    uint8_t sum = 255 + len;
    for (int i = 0; i < len; i++) {
        sum += data[i];
    }
    buf[54 + len] = sum;
    buf[55 + len] = CMD_PACKET_END;

    uart_write_bytes(IM948_UART_NUM, (const char *) buf, 56 + len);
}

static uint32_t baud_code_to_rate(uint8_t baud_code)
{
    switch (baud_code) {
        case 0: return 9600;
        case 1: return 115200;
        case 2: return 230400;
        case 3: return 460800;
        default: return 0;
    }
}

static esp_err_t set_uart_baudrate(int baud_rate)
{
    ESP_RETURN_ON_ERROR(uart_set_baudrate(IM948_UART_NUM, baud_rate), TAG, "uart baud switch failed");
    uart_flush_input(IM948_UART_NUM);
    return ESP_OK;
}

static esp_err_t send_wake_command(void)
{
    uint8_t cmd_wake[] = {0x03};
    send_command(cmd_wake, 1);
    ESP_RETURN_ON_ERROR(uart_wait_tx_done(IM948_UART_NUM, pdMS_TO_TICKS(50)), TAG, "wake tx timeout");
    return ESP_OK;
}

static esp_err_t send_set_baud_command(uint8_t baud_code)
{
    uint8_t cmd_baud[] = {0x47, baud_code};
    send_command(cmd_baud, 2);
    ESP_RETURN_ON_ERROR(uart_wait_tx_done(IM948_UART_NUM, pdMS_TO_TICKS(50)), TAG, "baud tx timeout");
    return ESP_OK;
}

static esp_err_t send_parameter_commands(void)
{
    uint8_t cmd_param[] = {0x12, 5, 255, 0, 0, 250, 2, 4, 9, 0x00, 0x00};
    cmd_param[9] = (uint8_t) (IM948_REPORT_TAG & 0xFF);
    cmd_param[10] = (uint8_t) ((IM948_REPORT_TAG >> 8) & 0xFF);
    send_command(cmd_param, sizeof(cmd_param));
    ESP_RETURN_ON_ERROR(uart_wait_tx_done(IM948_UART_NUM, pdMS_TO_TICKS(50)), TAG, "param tx timeout");

    uint8_t cmd_auto[] = {0x19};
    send_command(cmd_auto, 1);
    ESP_RETURN_ON_ERROR(uart_wait_tx_done(IM948_UART_NUM, pdMS_TO_TICKS(50)), TAG, "auto tx timeout");
    return ESP_OK;
}

static void parse_packet(uint8_t *data, uint8_t len)
{
    if (len < 1) {
        return;
    }

    if (data[0] == 0x10) {
        if (len < 33) {
            return;
        }
        s_latest_status.report_hz = data[5];
        s_latest_status.gyro_filter = data[6];
        s_latest_status.accel_filter = data[7];
        s_latest_status.mag_filter = data[8];
        s_latest_status.report_tag = (uint16_t) (((uint16_t) data[10] << 8) | data[9]);
        s_latest_status.imu_on = ((data[4] >> 3) & 0x01u) != 0;
        s_latest_status.auto_report_on = ((data[4] >> 4) & 0x01u) != 0;
        s_latest_status.timestamp_us = esp_timer_get_time();
        if (s_latest_status.current_baud_rate == 0) {
            s_latest_status.current_baud_code = IM948_TARGET_BAUD_CODE;
            s_latest_status.current_baud_rate = IM948_TARGET_BAUD_RATE;
        }
        s_latest_status.valid = true;
        s_has_status = true;
        return;
    }

    if (data[0] == 0x48) {
        if (len < 2) {
            return;
        }
        s_latest_status.current_baud_code = data[1];
        s_latest_status.current_baud_rate = baud_code_to_rate(data[1]);
        s_latest_status.timestamp_us = esp_timer_get_time();
        s_latest_status.valid = true;
        s_has_status = true;
        return;
    }

    if (data[0] != 0x11 || len < 7) {
        return;
    }

    uint16_t tag = ((uint16_t) data[2] << 8) | data[1];
    uint8_t offset = 7;

    if (tag & 0x0001) offset += 6;
    if (tag & 0x0002) {
        s_latest_sample.accel_mps2.x = (int16_t) (((int16_t) data[offset + 1] << 8) | data[offset]) * SCALE_ACCEL;
        s_latest_sample.accel_mps2.y = (int16_t) (((int16_t) data[offset + 3] << 8) | data[offset + 2]) * SCALE_ACCEL;
        s_latest_sample.accel_mps2.z = (int16_t) (((int16_t) data[offset + 5] << 8) | data[offset + 4]) * SCALE_ACCEL;
        offset += 6;
    }
    if (tag & 0x0004) {
        s_latest_sample.gyro_dps.x = (int16_t) (((int16_t) data[offset + 1] << 8) | data[offset]) * SCALE_GYRO;
        s_latest_sample.gyro_dps.y = (int16_t) (((int16_t) data[offset + 3] << 8) | data[offset + 2]) * SCALE_GYRO;
        s_latest_sample.gyro_dps.z = (int16_t) (((int16_t) data[offset + 5] << 8) | data[offset + 4]) * SCALE_GYRO;
        offset += 6;
    }
    if (tag & 0x0008) offset += 6;
    if (tag & 0x0010) offset += 8;
    if (tag & 0x0020) {
        s_latest_sample.quat_wxyz[0] = (int16_t) (((int16_t) data[offset + 1] << 8) | data[offset]) * SCALE_QUAT;
        s_latest_sample.quat_wxyz[1] = (int16_t) (((int16_t) data[offset + 3] << 8) | data[offset + 2]) * SCALE_QUAT;
        s_latest_sample.quat_wxyz[2] = (int16_t) (((int16_t) data[offset + 5] << 8) | data[offset + 4]) * SCALE_QUAT;
        s_latest_sample.quat_wxyz[3] = (int16_t) (((int16_t) data[offset + 7] << 8) | data[offset + 6]) * SCALE_QUAT;
        offset += 8;
    }

    if ((tag & 0x0040) && offset + 6 <= len) {
        s_latest_sample.euler_deg.x = (int16_t) (((int16_t) data[offset + 1] << 8) | data[offset]) * SCALE_ANGLE;
        s_latest_sample.euler_deg.y = (int16_t) (((int16_t) data[offset + 3] << 8) | data[offset + 2]) * SCALE_ANGLE;
        s_latest_sample.euler_deg.z = (int16_t) (((int16_t) data[offset + 5] << 8) | data[offset + 4]) * SCALE_ANGLE;
    }

    s_latest_sample.timestamp_us = esp_timer_get_time();
    s_latest_sample.valid = true;
    s_has_data = true;
}

static void process_byte(uint8_t byte)
{
    if (s_packet_state == 0 && byte == CMD_PACKET_BEGIN) {
        s_packet_state = 1;
        s_packet_buf[0] = byte;
        s_packet_index = 1;
        s_checksum = 0;
    } else if (s_packet_state > 0 && s_packet_index < sizeof(s_packet_buf) - 1) {
        s_packet_buf[s_packet_index++] = byte;
        if (s_packet_state < 4) {
            s_checksum += byte;
        }

        switch (s_packet_state) {
            case 1: s_packet_state = 2; break;
            case 2: s_packet_state = (byte > 0 && byte <= 73) ? 3 : 0; break;
            case 3: if (s_packet_index >= s_packet_buf[2] + 3) s_packet_state = 4; break;
            case 4: s_packet_state = (s_checksum == byte) ? 5 : 0; break;
            case 5:
                s_packet_state = 0;
                if (byte == CMD_PACKET_END && s_packet_buf[2] > 0) {
                    parse_packet(&s_packet_buf[3], s_packet_buf[2]);
                }
                break;
            default:
                s_packet_state = 0;
                break;
        }
    } else {
        s_packet_state = 0;
    }
}

static void im948_uart_event_task(void *pvParameters)
{
    (void) pvParameters;

    uart_event_t event;
    uint8_t *buf = (uint8_t *) malloc(IM948_BUF_SIZE);
    if (!buf) {
        ESP_LOGE(TAG, "UART task alloc failed");
        vTaskDelete(NULL);
        return;
    }

    while (1) {
        if (xQueueReceive(s_uart_queue, &event, portMAX_DELAY) == pdTRUE) {
            switch (event.type) {
                case UART_DATA: {
                    size_t remaining = event.size;
                    while (remaining > 0) {
                        int to_read = (remaining > IM948_BUF_SIZE) ? IM948_BUF_SIZE : (int) remaining;
                        int len = uart_read_bytes(IM948_UART_NUM, buf, to_read, 0);
                        if (len <= 0) {
                            break;
                        }
                        for (int i = 0; i < len; i++) {
                            process_byte(buf[i]);
                        }
                        remaining -= len;
                    }
                    break;
                }
                case UART_FIFO_OVF:
                case UART_BUFFER_FULL:
                    uart_flush_input(IM948_UART_NUM);
                    xQueueReset(s_uart_queue);
                    break;
                default:
                    break;
            }
        }
    }
}

static esp_err_t drain_uart_bytes(void)
{
    size_t buffered = 0;
    if (uart_get_buffered_data_len(IM948_UART_NUM, &buffered) != ESP_OK || buffered == 0) {
        return ESP_OK;
    }

    uint8_t data[IM948_BUF_SIZE];
    while (buffered > 0) {
        int to_read = (buffered > IM948_BUF_SIZE) ? IM948_BUF_SIZE : (int) buffered;
        int len = uart_read_bytes(IM948_UART_NUM, data, to_read, 0);
        if (len <= 0) {
            break;
        }
        for (int i = 0; i < len; i++) {
            process_byte(data[i]);
        }
        buffered -= len;
    }

    return ESP_OK;
}

static bool wait_for_sample_ms(uint32_t timeout_ms)
{
    const int64_t deadline_us = esp_timer_get_time() + ((int64_t) timeout_ms * 1000LL);
    while (esp_timer_get_time() < deadline_us) {
        if (drain_uart_bytes() != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        if (s_has_data) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return false;
}

static bool wait_for_status_ms(uint32_t timeout_ms)
{
    const int64_t deadline_us = esp_timer_get_time() + ((int64_t) timeout_ms * 1000LL);
    while (esp_timer_get_time() < deadline_us) {
        if (drain_uart_bytes() != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        if (s_has_status) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return false;
}

static bool probe_stream_at_baud(int baud_rate, bool send_wake, bool send_params, uint32_t timeout_ms)
{
    s_has_data = false;
    memset(&s_latest_sample, 0, sizeof(s_latest_sample));
    uart_flush_input(IM948_UART_NUM);
    if (set_uart_baudrate(baud_rate) != ESP_OK) {
        return false;
    }
    if (send_wake) {
        if (send_wake_command() != ESP_OK) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (send_params) {
        if (send_parameter_commands() != ESP_OK) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(120));
    }
    return wait_for_sample_ms(timeout_ms);
}

esp_err_t driver_im948_init(gpio_num_t tx_gpio, gpio_num_t rx_gpio)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_has_data = false;
    s_has_status = false;
    memset(&s_latest_sample, 0, sizeof(s_latest_sample));
    memset(&s_latest_status, 0, sizeof(s_latest_status));

    uart_config_t uart_config = {
        .baud_rate = IM948_BOOT_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_RETURN_ON_ERROR(uart_driver_install(IM948_UART_NUM, IM948_RX_BUFFER_SIZE, 0,
                                            IM948_EVENT_QUEUE_SIZE, &s_uart_queue, 0), TAG, "uart install failed");
    ESP_RETURN_ON_ERROR(uart_param_config(IM948_UART_NUM, &uart_config), TAG, "uart config failed");
    ESP_RETURN_ON_ERROR(uart_set_pin(IM948_UART_NUM, tx_gpio, rx_gpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE),
                        TAG, "uart pin failed");

    vTaskDelay(pdMS_TO_TICKS(200));

    bool have_stream = false;
    int working_baud = 0;

    if (probe_stream_at_baud(IM948_TARGET_BAUD_RATE, false, false, 300)) {
        ESP_LOGI(TAG, "IM948 direct probe at %d baud succeeded", IM948_TARGET_BAUD_RATE);
        have_stream = true;
        working_baud = IM948_TARGET_BAUD_RATE;
    } else {
        ESP_LOGW(TAG, "IM948 direct probe at %d baud had no valid stream", IM948_TARGET_BAUD_RATE);
    }

    if (!have_stream) {
        if (!probe_stream_at_baud(IM948_BOOT_BAUD_RATE, true, true, 1500)) {
            ESP_LOGE(TAG, "IM948 probe at boot baud %d also failed", IM948_BOOT_BAUD_RATE);
            return ESP_ERR_TIMEOUT;
        }

        ESP_LOGI(TAG, "IM948 probe at boot baud %d succeeded", IM948_BOOT_BAUD_RATE);
        working_baud = IM948_BOOT_BAUD_RATE;

#if IM948_TARGET_BAUD_RATE != IM948_BOOT_BAUD_RATE
        ESP_RETURN_ON_ERROR(send_set_baud_command(IM948_TARGET_BAUD_CODE), TAG, "set baud command failed");
        vTaskDelay(pdMS_TO_TICKS(80));
        if (!probe_stream_at_baud(IM948_TARGET_BAUD_RATE, true, true, 1500)) {
            ESP_LOGW(TAG, "IM948 did not produce stream after switch to %d, staying at %d",
                     IM948_TARGET_BAUD_RATE, IM948_BOOT_BAUD_RATE);
            ESP_RETURN_ON_ERROR(set_uart_baudrate(IM948_BOOT_BAUD_RATE), TAG, "restore boot baud failed");
            if (!probe_stream_at_baud(IM948_BOOT_BAUD_RATE, true, true, 1500)) {
                return ESP_ERR_TIMEOUT;
            }
            working_baud = IM948_BOOT_BAUD_RATE;
        } else {
            ESP_LOGI(TAG, "IM948 switch to %d baud verified by direct probe", IM948_TARGET_BAUD_RATE);
            working_baud = IM948_TARGET_BAUD_RATE;
        }
#endif
    }

    ESP_RETURN_ON_ERROR(set_uart_baudrate(working_baud), TAG, "set working baud failed");
    ESP_RETURN_ON_ERROR(send_parameter_commands(), TAG, "parameter command failed");
    vTaskDelay(pdMS_TO_TICKS(120));
    (void) driver_im948_request_device_status();
    vTaskDelay(pdMS_TO_TICKS(20));
    (void) driver_im948_request_baudrate();
    vTaskDelay(pdMS_TO_TICKS(150));

    if (wait_for_status_ms(200)) {
        ESP_LOGI(TAG, "IM948 status: baud=%lu report_hz=%u report_tag=0x%04x gyro_f=%u acc_f=%u mag_f=%u auto=%d imu=%d",
                 (unsigned long) s_latest_status.current_baud_rate,
                 s_latest_status.report_hz,
                 s_latest_status.report_tag,
                 s_latest_status.gyro_filter,
                 s_latest_status.accel_filter,
                 s_latest_status.mag_filter,
                 s_latest_status.auto_report_on ? 1 : 0,
                 s_latest_status.imu_on ? 1 : 0);
    } else {
        ESP_LOGW(TAG, "IM948 status readback timed out");
    }

    if (s_uart_task_handle == NULL) {
        BaseType_t ret = xTaskCreate(im948_uart_event_task, "im948_uart", 3072, NULL, 7, &s_uart_task_handle);
        if (ret != pdPASS) {
            return ESP_FAIL;
        }
    }

    s_initialized = true;
    ESP_LOGI(TAG, "IM948 initialized on TX:%d RX:%d, working_baud=%d, target_baud=%d, reportTag=0x%04x",
             tx_gpio, rx_gpio, working_baud, IM948_TARGET_BAUD_RATE, IM948_REPORT_TAG);
    return ESP_OK;
}

esp_err_t driver_im948_update(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    return drain_uart_bytes();
}

esp_err_t driver_im948_get_sample(im948_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_has_data) {
        return ESP_ERR_NOT_FOUND;
    }

    *out_sample = s_latest_sample;
    return ESP_OK;
}

esp_err_t driver_im948_request_device_status(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t cmd[] = {0x10};
    send_command(cmd, 1);
    return uart_wait_tx_done(IM948_UART_NUM, pdMS_TO_TICKS(50));
}

esp_err_t driver_im948_request_baudrate(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t cmd[] = {0x48};
    send_command(cmd, 1);
    return uart_wait_tx_done(IM948_UART_NUM, pdMS_TO_TICKS(50));
}

esp_err_t driver_im948_get_device_status(im948_device_status_t *out_status)
{
    if (out_status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_has_status) {
        return ESP_ERR_NOT_FOUND;
    }

    *out_status = s_latest_status;
    return ESP_OK;
}
