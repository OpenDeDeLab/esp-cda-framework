#include "unity.h"
#include "unity_test_runner.h"
#include "esp_log.h"
#include "feedback_policy.h"
#include "Mockfeedback_hal.h"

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

void app_main(void)
{
    ESP_LOGI(TAG, "Running host POC tests");
    unity_run_menu();
}
