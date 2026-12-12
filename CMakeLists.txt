cmake_minimum_required(VERSION 3.20)
project(mesh_lora CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra -Wpedantic)

# Shared libraries. Order matters: cpp_log has no deps; cpp_http depends on
# liburing; cpp_ws depends on cpp_http (and, transitively, OpenSSL via the
# WS upgrade handshake).
add_subdirectory(libs/cpp_log)
add_subdirectory(libs/cpp_http)
add_subdirectory(libs/cpp_ws)

# Header-only contract types shared across services.
add_subdirectory(contract)

# Apps. Each app is its own executable and pulls in the libs it needs via
# its own CMakeLists.txt. We do not link the contract libs/apps to each
# other here — the apps remain independently runnable services.
add_subdirectory(apps/radio)
add_subdirectory(apps/gateway)
add_subdirectory(apps/web)