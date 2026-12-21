cmake_minimum_required(VERSION 3.24)
project(cccd_firmware LANGUAGES C ASM)

set(CCCD_FIRMWARE_NAME uart_echo CACHE STRING "Firmware target name")
set(CCCD_FIRMWARE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/example/uart_echo/main.c"
  CACHE FILEPATH "Firmware application source")
set(CCCD_FIRMWARE_FLASH_SIZE "" CACHE STRING "Optional firmware flash size override (e.g. 0x8000)")
option(CCCD_SECURE_BOOT "Build with ECDSA-P256 verified boot" OFF)
set(CCCD_BOOT_SIGNING_KEY "" CACHE FILEPATH "ECDSA-P256 private key for signing images")
set(CCCD_UART_PORT "" CACHE STRING "Serial/PTY device for flashing firmware (e.g. /dev/pts/X or /dev/ttyUSB0)")

if(NOT CCCD_PYTHON)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(CCCD_PYTHON "${Python3_EXECUTABLE}")
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/arch/soc_config.cmake")

add_subdirectory(arch)
add_subdirectory(drivers/hal)
add_subdirectory(middleware)

add_library(cccd_sdk INTERFACE)
target_link_libraries(cccd_sdk INTERFACE cccd_arch cccd_hal cccd_middleware)

set(CCCD_LD_FLASH_BASE "${CCCD_SOC_FLASH_BASE}")
set(CCCD_LD_SRAM_BASE "${CCCD_SOC_SRAM_BASE}")
set(CCCD_LD_SRAM_LENGTH "${CCCD_SOC_SRAM_SIZE}")
set(CCCD_LD_ENTRY_OFFSET "${CCCD_SOC_FLASH_ENTRY_OFFSET}")

math(EXPR _cccd_soc_flash_size "${CCCD_SOC_FLASH_SIZE}")
math(EXPR _cccd_soc_flash_bank_size "${CCCD_SOC_FLASH_BANK_SIZE}")

if(CCCD_FIRMWARE_FLASH_SIZE)
  math(EXPR _cccd_fw_flash_size "${CCCD_FIRMWARE_FLASH_SIZE}")
  if(_cccd_fw_flash_size EQUAL _cccd_soc_flash_bank_size)
    set(CCCD_LD_FLASH_LENGTH "${CCCD_SOC_FLASH_BANK_SIZE}")
  elseif(_cccd_fw_flash_size EQUAL _cccd_soc_flash_size)
    if(CCCD_SECURE_BOOT)
      set(CCCD_LD_FLASH_LENGTH "${CCCD_SOC_FLASH_SIGNED_LENGTH}")
    else()
      set(CCCD_LD_FLASH_LENGTH "${CCCD_SOC_FLASH_SIZE}")
    endif()
  else()
    message(FATAL_ERROR
      "Unsupported CCCD_FIRMWARE_FLASH_SIZE=${CCCD_FIRMWARE_FLASH_SIZE} "
      "(expected ${CCCD_SOC_FLASH_BANK_SIZE} or ${CCCD_SOC_FLASH_SIZE})")
  endif()
elseif(CCCD_SECURE_BOOT)
  set(CCCD_LD_FLASH_LENGTH "${CCCD_SOC_FLASH_SIGNED_LENGTH}")
else()
  set(CCCD_LD_FLASH_LENGTH "${CCCD_SOC_FLASH_SIZE}")
endif()

set(linker_script "${CMAKE_CURRENT_BINARY_DIR}/flash.ld")
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/arch/ld/flash.ld.in"
  "${linker_script}"
  @ONLY
)

set(firmware_target "${CCCD_FIRMWARE_NAME}")

add_executable(${firmware_target} "${CCCD_FIRMWARE_SOURCE}")
target_link_libraries(${firmware_target} PRIVATE cccd_sdk)
set_target_properties(${firmware_target} PROPERTIES SUFFIX ".elf")
target_link_options(${firmware_target} PRIVATE
  -march=rv32imc_zicsr_zifencei
  -mabi=ilp32
  "--ld-path=${CCCD_RISCV_LLD}"
  -nostdlib
  -Wl,--gc-sections
  "-T${linker_script}"
)
set_property(TARGET ${firmware_target} APPEND PROPERTY LINK_DEPENDS "${linker_script}")

set(flash_bin "${CMAKE_CURRENT_BINARY_DIR}/${firmware_target}.bin")
add_custom_command(
  OUTPUT "${flash_bin}"
  COMMAND ${CCCD_OBJCOPY_COMMAND} -O binary "$<TARGET_FILE:${firmware_target}>" "${flash_bin}"
  DEPENDS ${firmware_target}
  VERBATIM)

set(flash_outputs "${flash_bin}")
set(flash_image "${flash_bin}")

if(CCCD_SECURE_BOOT)
  find_program(CCCD_OPENSSL openssl REQUIRED)
  set(sign_tool "${CMAKE_CURRENT_SOURCE_DIR}/tools/sign_fw.py")
  if(CCCD_BOOT_SIGNING_KEY)
    set(sign_key "${CCCD_BOOT_SIGNING_KEY}")
  else()
    set(sign_key "${CMAKE_CURRENT_SOURCE_DIR}/boot_dev_key.pem")
  endif()
  set(signed_flash "${CMAKE_CURRENT_BINARY_DIR}/${firmware_target}.signed.bin")
  add_custom_command(
    OUTPUT "${signed_flash}"
    COMMAND "${CCCD_PYTHON}" "${sign_tool}" --openssl "${CCCD_OPENSSL}"
      sign "${sign_key}" "${flash_bin}" "${signed_flash}"
      --manifest-offset "${CCCD_SOC_FLASH_MANIFEST_OFFSET}"
      --entry-offset "${CCCD_SOC_FLASH_ENTRY_OFFSET}"
    DEPENDS "${flash_bin}" "${sign_key}" "${sign_tool}"
    VERBATIM)
  list(APPEND flash_outputs "${signed_flash}")
  set(flash_image "${signed_flash}")
endif()

add_custom_target(firmware_images ALL DEPENDS ${flash_outputs})

add_custom_target(flash
  COMMAND "${CCCD_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/flash_uart.py"
    --image "${flash_image}"
    --port "${CCCD_UART_PORT}"
    --baud "${CCCD_SOC_UART_BAUD}"
  DEPENDS ${flash_outputs} "${CMAKE_CURRENT_SOURCE_DIR}/tools/flash_uart.py"
  USES_TERMINAL
  VERBATIM)
