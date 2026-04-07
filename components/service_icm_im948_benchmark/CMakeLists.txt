set(reqs hal_interface common_data_types freertos esp_timer log)

if(NOT IDF_TARGET STREQUAL "linux")
    list(APPEND reqs esp_driver_gptimer esp_driver_usb_serial_jtag)
endif()

idf_component_register(
    SRCS "service_icm_im948_benchmark.c"
    INCLUDE_DIRS "include"
    REQUIRES ${reqs}
)
