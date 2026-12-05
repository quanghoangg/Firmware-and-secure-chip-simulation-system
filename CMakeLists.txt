cmake_minimum_required(VERSION 3.24)
project(cccd LANGUAGES CXX)

include(cmake/cccd-example.cmake)
cccd_add_example(uart_echo "${CMAKE_CURRENT_SOURCE_DIR}/sw/example/uart_echo/main.c")
