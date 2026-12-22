cmake_minimum_required(VERSION 3.24)
project(cccd_boot_rom LANGUAGES C ASM)

if(NOT CCCD_PYTHON)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(CCCD_PYTHON "${Python3_EXECUTABLE}")
endif()

get_filename_component(_default_boot_key_dir "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
option(CCCD_SECURE_BOOT "Build boot ROM with ECDSA-P256 verified boot" OFF)
set(CCCD_BOOT_KEY_DIR "${_default_boot_key_dir}" CACHE PATH
  "Directory containing boot_key.h for secure boot")
if("${CCCD_BOOT_KEY_DIR}" STREQUAL "")
  set(CCCD_BOOT_KEY_DIR "${_default_boot_key_dir}")
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/arch/soc_config.cmake")

set(rom_linker_script "${CMAKE_CURRENT_BINARY_DIR}/rom.ld")
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/arch/ld/rom.ld.in"
  "${rom_linker_script}"
  @ONLY
)

add_executable(boot_rom
  arch/startup/startup_rom.S
  boot_rom.c
  boot_ctrl.c
  boot_flash.c
  boot_uart.c
  boot_util.c
  uart_boot.c
)
set_target_properties(boot_rom PROPERTIES SUFFIX ".elf")
target_include_directories(boot_rom PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/arch/include"
  "${CMAKE_CURRENT_SOURCE_DIR}"
)

set(riscv_flags --target=riscv32-unknown-elf -march=rv32imc_zicsr_zifencei -mabi=ilp32)
target_compile_options(boot_rom PRIVATE
  ${riscv_flags}
  -Os -ffreestanding -ffunction-sections -fdata-sections
  $<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Werror>
)
target_link_options(boot_rom PRIVATE
  ${riscv_flags} "--ld-path=${CCCD_RISCV_LLD}" -nostdlib -Wl,--gc-sections
  "-T${rom_linker_script}"
)
set_property(TARGET boot_rom APPEND PROPERTY LINK_DEPENDS "${rom_linker_script}")

if(CCCD_SECURE_BOOT)
  if(NOT EXISTS "${CCCD_BOOT_KEY_DIR}/boot_key.h")
    message(FATAL_ERROR "Missing boot_key.h in CCCD_BOOT_KEY_DIR: ${CCCD_BOOT_KEY_DIR}")
  endif()
  target_sources(boot_rom PRIVATE
    boot_ecdsa_p256.c
    boot_hash.c
    boot_rng.c
    secure_boot.c
    "${CCCD_BOOT_KEY_DIR}/boot_key.h"
  )
  target_include_directories(boot_rom BEFORE PRIVATE "${CCCD_BOOT_KEY_DIR}")
  target_compile_definitions(boot_rom PRIVATE CCCD_SECURE_BOOT=1)
endif()

set(boot_binary "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.bin")
set(boot_vmem "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.vmem")
add_custom_command(
  OUTPUT "${boot_binary}" "${boot_vmem}"
  COMMAND ${CCCD_OBJCOPY_COMMAND} -O binary "$<TARGET_FILE:boot_rom>" "${boot_binary}"
  COMMAND "${CCCD_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/bin_to_vmem.py" "${boot_binary}" "${boot_vmem}"
  DEPENDS boot_rom "${CMAKE_CURRENT_SOURCE_DIR}/bin_to_vmem.py"
  VERBATIM)
add_custom_target(boot_rom_images ALL DEPENDS "${boot_binary}" "${boot_vmem}")
