cmake_minimum_required(VERSION 3.24)
project(honhon_aes_smoketest LANGUAGES CXX)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/honhon-example.cmake")
honhon_add_example(aes_smoketest "${CMAKE_CURRENT_SOURCE_DIR}/aes_smoketest.c")
