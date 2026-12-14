cmake_minimum_required(VERSION 3.24)
project(cccd_montgomery LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/cccd-example.cmake")
cccd_add_example(montgomery "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
