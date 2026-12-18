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
#
# Auth path:
#   - bcrypt: glibc 2.36 crypt_r() in libcrypt (libc/libcrypt.so.1).
#     Debian bookworm ships glibc 2.36 so no external libbcrypt is needed.
#   - JWT: libjwt (HS256).
#   - Postgres: libpqxx 6.4 (pkg-config only on bookworm).

add_library(web_lib STATIC
    src/router.cpp
    src/static_serve.cpp
    src/auth.cpp
)

add_executable(web src/main.cpp)
target_link_libraries(web PRIVATE web_lib)

add_executable(seed_admin src/seed_admin.cpp)
target_link_libraries(seed_admin PRIVATE web_lib)

target_include_directories(web_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_log/include
    ${CMAKE_SOURCE_DIR}/libs/cpp_http/include
    ${CMAKE_SOURCE_DIR}/contract
    ${PQXX_INCLUDE_DIRS}
)

target_link_libraries(web_lib PUBLIC
    cpp_log
    cpp_http
    ${PQXX_LIBRARIES}
    jwt
    crypt
)

# Executables need uring + Threads::Threads on top of web_lib.
target_link_libraries(web     PRIVATE uring Threads::Threads)
target_link_libraries(seed_admin PRIVATE cpp_log Threads::Threads)

if(BUILD_TESTING)
    add_executable(test_static_serve tests/test_static_serve.cpp)
    target_link_libraries(test_static_serve PRIVATE web_lib)
    add_test(NAME web_static_serve COMMAND test_static_serve)

    add_executable(test_router tests/test_router.cpp)
    target_link_libraries(test_router PRIVATE web_lib)
    add_test(NAME web_router COMMAND test_router)

    add_executable(test_auth tests/test_auth.cpp)
    target_link_libraries(test_auth PRIVATE web_lib)
    add_test(NAME web_auth COMMAND test_auth)
endif()
