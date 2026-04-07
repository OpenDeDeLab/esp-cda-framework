cmake_minimum_required(VERSION 3.16)

set(COMPONENTS main)
list(APPEND EXTRA_COMPONENT_DIRS
     "${CMAKE_CURRENT_LIST_DIR}/../../components/feedback_policy"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/common_data_types"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/feature_button_led_controller"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/hal_interface"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/hal_mock"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/service_sensor_sampler"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/lib_vqf"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/service_icm42688_vqf"
     "${CMAKE_CURRENT_LIST_DIR}/../../components/service_icm_im948_benchmark")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(host_poc)
