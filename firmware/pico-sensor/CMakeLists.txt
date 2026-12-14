cmake_minimum_required(VERSION 3.13)

# pico_sdk_init.cmake MUST be included before project() so it can set
# CMAKE_TOOLCHAIN_FILE; otherwise the system compiler is detected and the
# cross-compilation toolchain never applies.
set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
include(${PICO_SDK_PATH}/pico_sdk_init.cmake)

project(pico_sensor C CXX ASM)

set(PICO_BOARD pico_w CACHE STRING "Board type")

pico_sdk_init()

add_executable(pico_sensor
    src/main.cpp
    src/bme680.h
    src/bme680.cpp
)

target_link_libraries(pico_sensor
    pico_stdlib
    hardware_i2c
    -u _printf_float
)

target_include_directories(pico_sensor PRIVATE src ..)

pico_enable_stdio_usb(pico_sensor 1)
pico_enable_stdio_uart(pico_sensor 0)

pico_add_extra_outputs(pico_sensor)
