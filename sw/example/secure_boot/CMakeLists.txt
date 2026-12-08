cmake_minimum_required(VERSION 3.24)
project(cccd_secure_boot LANGUAGES CXX)

option(CCCD_SECURE_BOOT "Build with ECDSA-P256 verified boot" ON)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
cccd_add_example(uart_echo "${CMAKE_CURRENT_SOURCE_DIR}/../uart_echo/main.c")

if(BUILD_TESTING AND CCCD_SECURE_BOOT)
  foreach(case IN ITEMS valid payload manifest signature wrong-key unsigned)
    add_test(NAME cccd.secure_boot.${case}
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_boot.py"
        "$<TARGET_FILE:cccd-vp>" "${CMAKE_CURRENT_BINARY_DIR}/sw" "${case}")
    set_tests_properties(cccd.secure_boot.${case} PROPERTIES TIMEOUT 150)
  endforeach()
endif()
