cmake_minimum_required(VERSION 3.20)
project(contract NONE)

add_library(contract INTERFACE)
target_include_directories(contract INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})