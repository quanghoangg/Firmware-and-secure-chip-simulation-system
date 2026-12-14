if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/opentitan.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../hw/memory_map.cmake")
include(ExternalProject)
include(CTest)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(RISCV_TOOLCHAIN_ROOT "" CACHE PATH "LLVM installation prefix for the RV32 firmware")
option(CCCD_SECURE_BOOT "Build with ECDSA-P256 verified boot" OFF)
set(CCCD_BOOT_SIGNING_KEY "" CACHE FILEPATH "ECDSA-P256 private key for signing images")

function(cccd_add_example CCCD_FIRMWARE_NAME firmware_source)
  get_filename_component(cccd_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  set(firmware_dir "${CMAKE_CURRENT_BINARY_DIR}/sw")
  set(CCCD_ROM_BINARY "${firmware_dir}/boot_rom.bin")
  set(CCCD_FLASH "${firmware_dir}/${CCCD_FIRMWARE_NAME}.bin")
  if(CCCD_SECURE_BOOT)
    set(CCCD_FLASH "${firmware_dir}/${CCCD_FIRMWARE_NAME}.signed.bin")
  endif()

  ExternalProject_Add(cccd_firmware
    SOURCE_DIR "${cccd_root}/sw"
    BINARY_DIR "${firmware_dir}"
    CMAKE_ARGS
      "-DCMAKE_TOOLCHAIN_FILE=${cccd_root}/cmake/riscv-toolchain.cmake"
      "-DRISCV_TOOLCHAIN_ROOT=${RISCV_TOOLCHAIN_ROOT}"
      "-DCCCD_PYTHON=${Python3_EXECUTABLE}"
      "-DCCCD_FIRMWARE_NAME=${CCCD_FIRMWARE_NAME}"
      "-DCCCD_FIRMWARE_FLASH_SIZE=${CCCD_FIRMWARE_FLASH_SIZE}"
      "-DCCCD_FIRMWARE_SOURCE=${firmware_source}"
      "-DCCCD_SECURE_BOOT=${CCCD_SECURE_BOOT}"
      "-DCCCD_BOOT_SIGNING_KEY=${CCCD_BOOT_SIGNING_KEY}"
    BUILD_ALWAYS TRUE
    BUILD_BYPRODUCTS "${CCCD_ROM_BINARY}" "${CCCD_FLASH}"
    INSTALL_COMMAND ""
  )

  add_subdirectory("${cccd_root}/vp" vp)
endfunction()
