#pragma once

#include "common_data_types.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t service_icm42688_vqf_init(void);
esp_err_t service_icm42688_vqf_start(void);
esp_err_t service_icm42688_vqf_get_latest(icm42688_vqf_sample_t *out_sample);
esp_err_t service_icm42688_vqf_process_sample(const icm42688_engineering_sample_t *sample);

#ifdef __cplusplus
}
#endif
