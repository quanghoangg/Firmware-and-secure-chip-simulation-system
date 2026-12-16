cmake_minimum_required(VERSION 3.24)
project(cccd_boot_rom LANGUAGES C ASM)

get_filename_component(cccd_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(opentitan_dir "${cccd_root}/third_party/opentitan")

include("${cccd_root}/hw/memory_map.cmake")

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

set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(device/cccd.h.in "${generated}/cccd.h" @ONLY)

set(image_base ${CCCD_ROM_BASE})
set(image_size ${CCCD_ROM_SIZE})
configure_file(device/cccd.ld.in "${generated}/boot_rom.ld" @ONLY)

add_executable(boot_rom
  boot_rom.c
  uart_boot.c
  device/startup_cccd.S
  device/system_cccd.c
)
set_target_properties(boot_rom PROPERTIES SUFFIX ".elf")
target_include_directories(boot_rom PRIVATE
  "${opentitan_dir}"
  "${generated}"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${opentitan_dir}/sw/device/lib/base/freestanding"
)

set(riscv_flags --target=riscv32-unknown-elf -march=rv32imc_zicsr_zifencei -mabi=ilp32)
target_compile_options(boot_rom PRIVATE
  ${riscv_flags} -Os -ffreestanding -ffunction-sections -fdata-sections)
target_link_options(boot_rom PRIVATE
  ${riscv_flags} "--ld-path=${CCCD_RISCV_LLD}" -nostdlib -Wl,--gc-sections
  "-T${generated}/boot_rom.ld")
set_property(TARGET boot_rom APPEND PROPERTY LINK_DEPENDS "${generated}/boot_rom.ld")

if(CCCD_SECURE_BOOT)
  if(NOT EXISTS "${CCCD_BOOT_KEY_DIR}/boot_key.h")
    message(FATAL_ERROR "Missing boot_key.h in CCCD_BOOT_KEY_DIR: ${CCCD_BOOT_KEY_DIR}")
  endif()
  target_sources(boot_rom PRIVATE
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
