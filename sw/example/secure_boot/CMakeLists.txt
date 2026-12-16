cmake_minimum_required(VERSION 3.24)
project(cccd_secure_boot LANGUAGES NONE)

option(CCCD_SECURE_BOOT "Build with ECDSA-P256 verified boot" ON)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
cccd_add_example(uart_echo "${CMAKE_CURRENT_SOURCE_DIR}/../uart_echo/main.c")
