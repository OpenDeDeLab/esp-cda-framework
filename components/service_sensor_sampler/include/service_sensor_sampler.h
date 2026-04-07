#pragma once

#include "esp_err.h"
#include "common_data_types.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t service_sensor_sampler_init(void);
esp_err_t service_sensor_sampler_start(void);
esp_err_t service_sensor_sampler_get_latest(sensor_raw_snapshot_t *out_snapshot);

#ifdef __cplusplus
}
#endif
