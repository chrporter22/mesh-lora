cmake_minimum_required(VERSION 3.20)
project(cpp_http CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# libs/cpp_http: hand-rolled HTTP/1.1 parser + liburing async server.
# No cpp-httplib, no Boost.Beast, no uWebSockets. ~200 lines parser; the
# async server loop sits in server.cpp.
#
# Used by: apps/web, apps/gateway, apps/ml, apps/agent (P3), apps/telegram (P3),
# and (for control-plane endpoints) apps/radio.

add_library(cpp_http STATIC
    src/parser.cpp
    src/server.cpp
    src/response.cpp
)

target_include_directories(cpp_http PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cpp_http PUBLIC uring)
