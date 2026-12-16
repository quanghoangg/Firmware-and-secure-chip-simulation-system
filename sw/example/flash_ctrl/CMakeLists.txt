cmake_minimum_required(VERSION 3.24)
project(cccd_flash_ctrl LANGUAGES NONE)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
# Reserve the second bank for the page the example erases and programs.
set(CCCD_FIRMWARE_FLASH_SIZE "${CCCD_FLASH_BANK_SIZE}")
cccd_add_example(flash_ctrl "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
