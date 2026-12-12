cmake_minimum_required(VERSION 3.20)
project(web CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# apps/web: C++20 + liburing HTTP server.
#   - Serves the static Vite build from public/ via sendfile(2).
#   - Hosts REST endpoints (auth, settings, backtest control, notification
#     settings). Streaming endpoints stay on apps/gateway's WS.
#
# PRD §4 (apps/web): C++20, liburing.

add_executable(web
    src/main.cpp
    src/static_serve.cpp
    src/auth.cpp
)

target_include_directories(web PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_log/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_http/include
    ${CMAKE_SOURCE_DIR}/contract
)

target_link_libraries(web PRIVATE
    cpp_log
    cpp_http
    uring
    pqxx
    pthread
)
