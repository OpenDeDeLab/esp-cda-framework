#include "unity.h"
#include "unity_test_runner.h"
#include "esp_log.h"
#include "hal_interface.h"
#include "feedback_policy.h"
#include "Mockfeedback_hal.h"
#include "feature_button_led_controller.h"
#include "Mockfeature_button_led_port.h"
#include "service_icm_im948_benchmark.h"
#include "service_icm42688_vqf.h"
#include "service_sensor_sampler.h"

static const char *TAG = "HOST_POC_TEST";

void setUp(void)
{
}

void tearDown(void)
{
}

TEST_CASE("success feedback triggers one beep", "[feedback_policy]")
{
    feedback_hal_buzzer_beep_ExpectAndReturn(1, 100, 0, ESP_OK);

    TEST_ASSERT_EQUAL(ESP_OK, feedback_policy_show(FEEDBACK_POLICY_SUCCESS));
}

TEST_CASE("warning feedback triggers two beeps", "[feedback_policy]")
{
    feedback_hal_buzzer_beep_ExpectAndReturn(2, 100, 100, ESP_OK);

    TEST_ASSERT_EQUAL(ESP_OK, feedback_policy_show(FEEDBACK_POLICY_WARNING));
}

TEST_CASE("error feedback propagates HAL failure", "[feedback_policy]")
{
    feedback_hal_buzzer_beep_ExpectAndReturn(3, 100, 100, ESP_FAIL);

    TEST_ASSERT_EQUAL(ESP_FAIL, feedback_policy_show(FEEDBACK_POLICY_ERROR));
}

TEST_CASE("invalid feedback type is rejected", "[feedback_policy]")
{
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, feedback_policy_show((feedback_policy_type_t)999));
}

TEST_CASE("single click arms indicator and beeps once", "[button_led_controller]")
{
    feature_button_led_port_set_led_ExpectAndReturn(false, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_init());

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    feature_button_led_port_beep_ExpectAndReturn(1, 80, 20, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_handle_command(CMD_BUTTON_SINGLE_CLICK, 100));
}

TEST_CASE("double click enables heartbeat blinking sequence", "[button_led_controller]")
{
    feature_button_led_port_set_led_ExpectAndReturn(false, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_init());

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    feature_button_led_port_beep_ExpectAndReturn(1, 80, 20, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_handle_command(CMD_BUTTON_SINGLE_CLICK, 100));

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_handle_command(CMD_BUTTON_DOUBLE_CLICK, 150));

    feature_button_led_port_set_led_ExpectAndReturn(false, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_tick(400));

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_tick(1400));
}

TEST_CASE("long press enters panic blink then recovers", "[button_led_controller]")
{
    feature_button_led_port_set_led_ExpectAndReturn(false, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_init());

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    feature_button_led_port_beep_ExpectAndReturn(1, 80, 20, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_handle_command(CMD_BUTTON_SINGLE_CLICK, 100));

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    feature_button_led_port_beep_ExpectAndReturn(3, 120, 80, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_handle_command(CMD_BUTTON_LONG_PRESS, 200));

    feature_button_led_port_set_led_ExpectAndReturn(false, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_tick(350));

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_tick(500));

    feature_button_led_port_set_led_ExpectAndReturn(true, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_tick(5300));
}

TEST_CASE("invalid command is rejected by controller", "[button_led_controller]")
{
    feature_button_led_port_set_led_ExpectAndReturn(false, ESP_OK);
    TEST_ASSERT_EQUAL(ESP_OK, feature_button_led_controller_init());

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, feature_button_led_controller_handle_command(CMD_SYSTEM_ERROR, 0));
}

TEST_CASE("sensor sampler publishes latest raw snapshot", "[service_sensor_sampler]")
{
    sensor_raw_snapshot_t snapshot = { 0 };

    TEST_ASSERT_EQUAL(ESP_OK, service_sensor_sampler_init());
    TEST_ASSERT_EQUAL(ESP_OK, service_sensor_sampler_start());
    vTaskDelay(pdMS_TO_TICKS(20));
    TEST_ASSERT_EQUAL(ESP_OK, service_sensor_sampler_get_latest(&snapshot));
    TEST_ASSERT_TRUE(snapshot.valid);
    TEST_ASSERT_TRUE(snapshot.icm42688.valid);
    TEST_ASSERT_TRUE(snapshot.xv7011.valid);
    TEST_ASSERT_TRUE(snapshot.im948.valid);
    TEST_ASSERT_TRUE(snapshot.icm42688_eng.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, snapshot.im948.quat_wxyz[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, snapshot.im948.quat_wxyz[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, snapshot.im948.quat_wxyz[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, snapshot.im948.quat_wxyz[3]);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 9.80665f, snapshot.icm42688_eng.accel_mps2.z);
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 100.0f, snapshot.icm42688_eng.gyro_dps.z);
}

TEST_CASE("hal mock publishes IM948 device status", "[hal_mock_im948]")
{
    im948_device_status_t status = { 0 };

    TEST_ASSERT_EQUAL(ESP_OK, hal_imu_request_device_status());
    TEST_ASSERT_EQUAL(ESP_OK, hal_imu_request_baudrate());
    TEST_ASSERT_EQUAL(ESP_OK, hal_imu_get_device_status(&status));
    TEST_ASSERT_TRUE(status.valid);
    TEST_ASSERT_EQUAL_UINT32(115200, status.current_baud_rate);
    TEST_ASSERT_EQUAL_UINT8(30, status.report_hz);
    TEST_ASSERT_EQUAL_HEX16(0x0066, status.report_tag);
    TEST_ASSERT_TRUE(status.imu_on);
    TEST_ASSERT_TRUE(status.auto_report_on);
}

TEST_CASE("icm42688 VQF service initializes", "[service_icm42688_vqf]")
{
    TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_init());
}

TEST_CASE("icm42688 VQF no-motion sample stays near level", "[service_icm42688_vqf]")
{
    icm42688_engineering_sample_t sample = { 0 };
    icm42688_vqf_sample_t out = { 0 };

    TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_init());

    sample.accel_mps2.z = 9.80665f;
    sample.valid = true;

    for (int i = 0; i < 600; ++i) {
        sample.timestamp_us = (uint64_t) (i + 1) * 4000ULL;
        TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_process_sample(&sample));
    }

    TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_get_latest(&out));
    TEST_ASSERT_TRUE(out.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 0.0f, out.euler_deg.x);
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 0.0f, out.euler_deg.y);
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 0.0f, out.euler_deg.z);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, out.gyro_radps.z);
    TEST_ASSERT_EQUAL_UINT32(0, out.overrun_count);
    TEST_ASSERT_TRUE(out.rest_detected);
}

TEST_CASE("icm42688 VQF tracks bias visibility under static gyro offset", "[service_icm42688_vqf]")
{
    icm42688_engineering_sample_t sample = { 0 };
    icm42688_vqf_sample_t out = { 0 };

    TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_init());

    sample.accel_mps2.z = 9.80665f;
    sample.gyro_dps.z = 0.3f;
    sample.valid = true;

    for (int i = 0; i < 1200; ++i) {
        sample.timestamp_us = (uint64_t) (i + 1) * 4000ULL;
        TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_process_sample(&sample));
    }

    TEST_ASSERT_EQUAL(ESP_OK, service_icm42688_vqf_get_latest(&out));
    TEST_ASSERT_TRUE(out.valid);
    TEST_ASSERT_TRUE(out.rest_detected);
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 0.3f, out.bias_z_dps);
    TEST_ASSERT_EQUAL_UINT32(0, out.overrun_count);
}

TEST_CASE("icm im948 benchmark service publishes combined sample", "[service_icm_im948_benchmark]")
{
    icm_im948_benchmark_sample_t sample = { 0 };

    TEST_ASSERT_EQUAL(ESP_OK, service_icm_im948_benchmark_init());
    TEST_ASSERT_EQUAL(ESP_OK, service_icm_im948_benchmark_start());
    vTaskDelay(pdMS_TO_TICKS(20));
    TEST_ASSERT_EQUAL(ESP_OK, service_icm_im948_benchmark_get_latest(&sample));
    TEST_ASSERT_TRUE(sample.valid);
    TEST_ASSERT_TRUE(sample.icm.valid);
    TEST_ASSERT_TRUE(sample.im948.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 9.80665f, sample.icm.accel_mps2.z);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, sample.im948.quat_wxyz[0]);
    TEST_ASSERT_EQUAL_UINT32(0, sample.overrun_count);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Running host POC tests");
    unity_run_menu();
}
