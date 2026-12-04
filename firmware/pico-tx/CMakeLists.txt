cmake_minimum_required(VERSION 3.13)

# pico_sdk_init.cmake MUST be included before project() so it can set
# CMAKE_TOOLCHAIN_FILE; otherwise the system compiler is detected and the
# cross-compilation toolchain never applies.
set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
include(${PICO_SDK_PATH}/pico_sdk_init.cmake)

project(pico_tx C CXX ASM)

set(PICO_BOARD pico_w CACHE STRING "Board type")

pico_sdk_init()

add_executable(pico_tx
    src/main.cpp
    src/uart_config.h
)

target_include_directories(pico_tx PRIVATE src)

target_link_libraries(pico_tx
    pico_stdlib
    hardware_uart
)

pico_enable_stdio_usb(pico_tx 1)
pico_enable_stdio_uart(pico_tx 0)

pico_add_extra_outputs(pico_tx)
