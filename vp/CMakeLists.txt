cmake_minimum_required(VERSION 3.24)
project(cccd_vp LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

if(POLICY CMP0144)
  cmake_policy(SET CMP0144 NEW)
endif()
if(EXISTS "$ENV{VERILATOR_ROOT}/share/verilator/verilator-config.cmake")
  set(ENV{VERILATOR_ROOT} "$ENV{VERILATOR_ROOT}/share/verilator")
endif()
if(NOT "$ENV{VERILATOR_ROOT}" STREQUAL "")
  if(NOT EXISTS "$ENV{VERILATOR_ROOT}/verilator-config.cmake")
    message(FATAL_ERROR
      "VERILATOR_ROOT must contain verilator-config.cmake or share/verilator/verilator-config.cmake: $ENV{VERILATOR_ROOT}")
  endif()
  # Use the installation selected by the environment, including on a cached build.
  set(verilator_DIR "$ENV{VERILATOR_ROOT}" CACHE PATH "Verilator CMake configuration" FORCE)
  set(VERILATOR_ROOT "$ENV{VERILATOR_ROOT}" CACHE PATH "Verilator runtime directory" FORCE)
  unset(VERILATOR_BIN CACHE)
endif()
find_package(verilator CONFIG REQUIRED HINTS ENV VERILATOR_ROOT)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

include(../cmake/cccd-rtl.cmake)
include(ExternalProject)

option(CCCD_SECURE_BOOT "Build boot ROM with ECDSA-P256 verified boot" OFF)
set(CCCD_BOOT_KEY_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH
  "Directory containing boot_key.h for secure boot")
option(CCCD_AES_ROUND_TRACE "Enable AES round trace output in simulation" OFF)
set(RISCV_TOOLCHAIN_ROOT "" CACHE PATH "LLVM installation prefix for the RV32 boot ROM")

get_filename_component(cccd_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(boot_rom_dir "${CMAKE_CURRENT_BINARY_DIR}/boot_rom")
set(CCCD_ROM_BINARY "${boot_rom_dir}/boot_rom.bin")

ExternalProject_Add(cccd_boot_rom
  SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/boot_rom"
  BINARY_DIR "${boot_rom_dir}"
  CMAKE_ARGS
    "-DCMAKE_TOOLCHAIN_FILE=${cccd_root}/cmake/riscv-toolchain.cmake"
    "-DRISCV_TOOLCHAIN_ROOT=${RISCV_TOOLCHAIN_ROOT}"
    "-DCCCD_PYTHON=${Python3_EXECUTABLE}"
    "-DCCCD_SECURE_BOOT=${CCCD_SECURE_BOOT}"
    "-DCCCD_BOOT_KEY_DIR=${CCCD_BOOT_KEY_DIR}"
  BUILD_ALWAYS TRUE
  BUILD_BYPRODUCTS "${CCCD_ROM_BINARY}"
  INSTALL_COMMAND ""
)

set(embedded_rom "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.cpp")
set(embed_tool "${CMAKE_CURRENT_SOURCE_DIR}/embed_boot_rom.py")
add_custom_command(
  OUTPUT "${embedded_rom}"
  COMMAND "${Python3_EXECUTABLE}" "${embed_tool}"
    "${CCCD_ROM_BINARY}" "${embedded_rom}" 16384
  DEPENDS cccd_boot_rom "${CCCD_ROM_BINARY}" "${embed_tool}"
  VERBATIM)

add_executable(cccd-vp src/main.cpp src/uart_pty.cpp src/iso7816_reader.cpp src/iso14443_reader.cpp "${embedded_rom}")
target_compile_features(cccd-vp PRIVATE cxx_std_17)
target_link_libraries(cccd-vp PRIVATE util)
target_compile_definitions(cccd-vp PRIVATE
  "CCCD_DEFAULT_LOG_UART0=\"${CMAKE_BINARY_DIR}/uart0.log\""
  "CCCD_DEFAULT_LOG_UART1=\"${CMAKE_BINARY_DIR}/uart1.log\"")
add_dependencies(cccd-vp cccd_boot_rom)

if(CCCD_AES_ROUND_TRACE)
  set(aes_trace_arg +define+CCCD_AES_ROUND_TRACE)
endif()

verilate(cccd-vp
  PREFIX Vvp_top
  TOP_MODULE vp_top
  SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/rtl/opentitan.vlt"
    ${CCCD_RTL_LINTS}
    ${CCCD_RTL_PACKAGES}
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_soc_pkg.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_bus.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso7816.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso7816_serial.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso14443_phy.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso14443_anticoll.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso14443.sv"
    ${CCCD_RTL_SOURCES}
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_mont_mul256.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_mont.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_top.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/rtl/uartdpi.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/rtl/vp_top.sv"
  VERILATOR_ARGS
    ${CCCD_RTL_ARGS}
    ${aes_trace_arg}
)

add_custom_target(run_vp
  COMMAND "$<TARGET_FILE:cccd-vp>"
  DEPENDS cccd-vp
  USES_TERMINAL
  VERBATIM
)
