cmake_minimum_required(VERSION 3.20)
project(radio CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# apps/radio: C++20 + liburing service that drives the Pi-side SX1262 HAT
# over UART (AT commands), parses frames, persists to Postgres, and emits
# JSON to a local Unix socket for apps/gateway to consume.
#
# PRD §4 (apps/radio): C++20, liburing, libgpiod, termios.

add_executable(radio
    src/main.cpp
)

target_include_directories(radio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_log/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_http/include
    ${CMAKE_SOURCE_DIR}/contract
    ${PQXX_INCLUDE_DIRS}
)

target_link_libraries(radio PRIVATE
    cpp_log
    cpp_http
    uring
    ${PQXX_LIBRARIES}
    Threads::Threads
)

# Stub: real link list lands when the service is implemented.
# For now this just compiles an empty main.
