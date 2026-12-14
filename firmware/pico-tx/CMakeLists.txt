cmake_minimum_required(VERSION 3.13)

# pico_sdk_init.cmake MUST be included before project() so it can set
# CMAKE_TOOLCHAIN_FILE; otherwise the system compiler is detected and the
# cross-compilation toolchain never applies.
set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
include(${PICO_SDK_PATH}/pico_sdk_init.cmake)

project(pico_tx C CXX ASM)

set(PICO_BOARD pico_w CACHE STRING "Board type")

pico_sdk_init()

# Generate the LORA_PSK[32] array from the LORA_PSK_HEX env var. See
# firmware/lora_psk.cmake for the parsing rules. Source-of-truth for the PSK
# is Vault secret/lora/channel/<idx>/psk (PRD §5); P1 builds pass the hex via
# the environment:  LORA_PSK_HEX=<64 hex> docker compose run --rm pico-build ...
include(${CMAKE_CURRENT_SOURCE_DIR}/../lora_psk.cmake)
generate_lora_psk(LORA_PSK_BYTES ${CMAKE_CURRENT_BINARY_DIR}/lora_psk_data.c)

add_executable(pico_tx
    src/main.cpp
    src/uart_config.h
    src/lora_frame.h
    src/lora_frame.cpp
    src/at_cmd.h
    src/at_cmd.cpp
    src/at_forwarder.h
    src/at_forwarder.cpp
    ../lora_psk.c
    ${CMAKE_CURRENT_BINARY_DIR}/lora_psk_data.c
)

target_include_directories(pico_tx PRIVATE src ..)

# mbedtls ships as a Pico SDK submodule at ${PICO_SDK_PATH}/lib/mbedtls/.
# We pull only the AES + GCM pieces by add_subdirectory()ing just the
# library/ subdir with USE_STATIC_MBEDTLS_LIBRARY=ON. This compiles mbedtls
# 3.x from source for the cross-compile target (no host-arch .a/.so issues).
# Our config at src/mbedtls_config.h keeps only AES + GCM + deps, disabling
# entropy/timing/net/TLS/PK/ASN/X509/etc. (none of those are portable to
# bare-metal).
set(MBEDTLS_DIR ${PICO_SDK_PATH}/lib/mbedtls)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(LINK_WITH_PTHREAD OFF CACHE BOOL "" FORCE)
set(LINK_WITH_TRUSTED_STORAGE OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
# MBEDTLS_USER_CONFIG_FILE is included by mbedtls/config.h before any of the
# default feature toggles, so #undef-ing a default in our config disables
# that module at compile time. Use an absolute path so it resolves under
# the mbedtls subdir build's working directory.
set(MBEDTLS_USER_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/mbedtls_config.h")
add_compile_definitions(MBEDTLS_USER_CONFIG_FILE="${MBEDTLS_USER_CONFIG_FILE}")
add_subdirectory(${PICO_SDK_PATH}/lib/mbedtls/library ${CMAKE_CURRENT_BINARY_DIR}/mbedtls_build EXCLUDE_FROM_ALL)

target_link_libraries(pico_tx
    pico_stdlib
    hardware_uart
    mbedtls
    mbedx509
    mbedcrypto
    -u _printf_float
)

pico_enable_stdio_usb(pico_tx 1)
pico_enable_stdio_uart(pico_tx 0)

pico_add_extra_outputs(pico_tx)
