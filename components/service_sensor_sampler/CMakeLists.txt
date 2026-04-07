set(reqs hal_interface common_data_types freertos esp_timer log)

if(NOT IDF_TARGET STREQUAL "linux")
    list(APPEND reqs esp_driver_gptimer)
endif()

idf_component_register(
    SRCS "service_sensor_sampler.c"
    INCLUDE_DIRS "include"
    REQUIRES ${reqs}
)
