set(srcs "")

if(CONFIG_HAL_IMPL_MOCK)
    set(srcs "hal_mock.c" "hal_mock_sensors.c")
endif()

idf_component_register(
    SRCS ${srcs}
    PRIV_REQUIRES hal_interface
)
