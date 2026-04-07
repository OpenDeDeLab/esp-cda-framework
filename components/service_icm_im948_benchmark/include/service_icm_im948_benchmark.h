#pragma once

#include "common_data_types.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t service_icm_im948_benchmark_init(void);
esp_err_t service_icm_im948_benchmark_start(void);
esp_err_t service_icm_im948_benchmark_get_latest(icm_im948_benchmark_sample_t *out_sample);

#ifdef __cplusplus
}
#endif
