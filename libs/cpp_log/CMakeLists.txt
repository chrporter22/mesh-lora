cmake_minimum_required(VERSION 3.20)
project(cpp_log CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# libs/cpp_log: shared NDJSON structured logger with redactor.
# Emits one JSON object per line to stdout. The redactor replaces any
# value matching the secret-hygiene regex list with "<REDACTED>".

add_library(cpp_log STATIC
    src/log.cpp
    src/redact.cpp
)

target_include_directories(cpp_log PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_package(Threads REQUIRED)

# Threads::Threads for gettid() in the structured-log prefix when caller wants it.
target_link_libraries(cpp_log PUBLIC Threads::Threads)

if(BUILD_TESTING)
    add_executable(test_log tests/test_log.cpp)
    target_link_libraries(test_log PRIVATE cpp_log)
    add_test(NAME cpp_log COMMAND test_log)
endif()
