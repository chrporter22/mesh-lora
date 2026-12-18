cmake_minimum_required(VERSION 3.20)
project(cpp_ws CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# libs/cpp_ws: hand-rolled RFC 6455 WebSocket frame codec on top of
# libs/cpp_http. ~150 lines of frame encode/decode plus the upgrade
# handshake helpers. No uWebSockets, no libwebsockets.

add_library(cpp_ws STATIC
    src/frame.cpp
    src/handshake.cpp
)

target_include_directories(cpp_ws PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cpp_ws PUBLIC cpp_http ssl crypto)

if(BUILD_TESTING)
    add_executable(test_frame tests/test_frame.cpp)
    target_link_libraries(test_frame PRIVATE cpp_ws cpp_http)
    add_test(NAME cpp_ws_frame COMMAND test_frame)
endif()
