cmake_minimum_required(VERSION 3.20)
project(gateway CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# apps/gateway: C++20 + liburing WebSocket fan-out server.
# PRD §4 (apps/gateway): WS fan-out (hand-rolled RFC 6455 codec), JWT auth,
# Postgres LISTEN/NOTIFY → broadcast to UI clients.

add_executable(gateway
    src/main.cpp
)

target_include_directories(gateway PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_log/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_http/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_ws/include
    ${CMAKE_SOURCE_DIR}/contract
    ${PQXX_INCLUDE_DIRS}
)

target_link_libraries(gateway PRIVATE
    cpp_log
    cpp_http
    cpp_ws
    uring
    ${PQXX_LIBRARIES}
    Threads::Threads
)
