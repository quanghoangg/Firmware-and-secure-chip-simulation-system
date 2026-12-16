include("${CMAKE_CURRENT_LIST_DIR}/../hw/memory_map.cmake")
include(ExternalProject)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(RISCV_TOOLCHAIN_ROOT "" CACHE PATH "LLVM installation prefix for the RV32 firmware")
option(CCCD_SECURE_BOOT "Build with ECDSA-P256 verified boot" OFF)
set(CCCD_BOOT_SIGNING_KEY "" CACHE FILEPATH "ECDSA-P256 private key for signing images")
set(CCCD_UART_PORT "" CACHE STRING "Serial/PTY device for flashing firmware (e.g. /dev/pts/X or /dev/ttyUSB0)")

function(cccd_add_example CCCD_FIRMWARE_NAME firmware_source)
  get_filename_component(cccd_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  set(firmware_dir "${CMAKE_CURRENT_BINARY_DIR}/sw")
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
      "-DCCCD_UART_PORT=${CCCD_UART_PORT}"
    BUILD_ALWAYS TRUE
    BUILD_BYPRODUCTS "${CCCD_FLASH}"
    INSTALL_COMMAND ""
  )

  add_custom_target(flash
    COMMAND "${Python3_EXECUTABLE}" "${cccd_root}/sw/flash_uart.py"
      --image "${CCCD_FLASH}"
      --port "${CCCD_UART_PORT}"
      --baud "${CCCD_UART_BAUD}"
    DEPENDS cccd_firmware "${cccd_root}/sw/flash_uart.py"
    USES_TERMINAL
    VERBATIM
  )
endfunction()
