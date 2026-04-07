set(reqs hal_interface common_data_types freertos esp_timer log lib_vqf)

if(NOT IDF_TARGET STREQUAL "linux")
    list(APPEND reqs esp_driver_gptimer)
endif()

idf_component_register(
    SRCS "service_icm42688_vqf.cpp"
    INCLUDE_DIRS "include"
    REQUIRES ${reqs}
)
