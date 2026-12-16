cmake_minimum_required(VERSION 3.24)
project(cccd_aes LANGUAGES NONE)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
cccd_add_example(aes "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
