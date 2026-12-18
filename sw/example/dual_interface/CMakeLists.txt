cmake_minimum_required(VERSION 3.24)
project(cccd_dual_interface LANGUAGES NONE)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
cccd_add_example(dual_interface "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
