cmake_minimum_required(VERSION 3.24)
project(cccd_sha256 LANGUAGES NONE)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
cccd_add_example(sha256 "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
