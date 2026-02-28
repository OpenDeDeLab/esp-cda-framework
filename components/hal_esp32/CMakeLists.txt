set(srcs "")

if(CONFIG_HAL_IMPL_ESP32)
    set(srcs "hal_esp32.c")
endif()

idf_component_register(
    SRCS ${srcs}
    PRIV_REQUIRES hal_interface
                  driver_buzzer
                  driver_led
                  driver_button
)
