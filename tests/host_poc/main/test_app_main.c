#include "unity.h"
#include "unity_test_runner.h"
#include "esp_log.h"
#include "feedback_policy.h"
#include "Mockfeedback_hal.h"
#include "feature_button_led_controller.h"
#include "Mockfeature_button_led_port.h"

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

void app_main(void)
{
    ESP_LOGI(TAG, "Running host POC tests");
    unity_run_menu();
}
