set(srcs "")

if(CONFIG_HAL_IMPL_ESP32)
    set(srcs "hal_esp32.c" "hal_esp32_sensors.c")
endif()

idf_component_register(
    SRCS ${srcs}
    PRIV_REQUIRES hal_interface
                  driver_im948
                  driver_icm42688
                  driver_xv7011
                  driver_buzzer
                  driver_led
                  driver_button
                  esp_driver_spi
)
