cmake_minimum_required(VERSION 3.24)
project(honhon_csrng LANGUAGES CXX)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/honhon-example.cmake")
honhon_add_example(csrng "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
