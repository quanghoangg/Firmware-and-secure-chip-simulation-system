cmake_minimum_required(VERSION 3.24)
project(cccd_firmware LANGUAGES C ASM)

include(../hw/memory_map.cmake)

set(CCCD_FIRMWARE_NAME uart_echo CACHE STRING "Firmware target name")
set(CCCD_FIRMWARE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/example/uart_echo/main.c"
  CACHE FILEPATH "Firmware application source")
set(firmware_target "${CCCD_FIRMWARE_NAME}")

set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
get_filename_component(opentitan_dir "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/opentitan" ABSOLUTE)

configure_file(device/cccd.h.in "${generated}/cccd.h" @ONLY)
set(image_base ${CCCD_ROM_BASE})
set(image_size ${CCCD_ROM_SIZE})
configure_file(device/cccd.ld.in "${generated}/boot_rom.ld" @ONLY)
set(image_base ${CCCD_FLASH_BASE})
set(image_size ${CCCD_FLASH_SIZE})
if(CCCD_FIRMWARE_FLASH_SIZE)
  if(CCCD_FIRMWARE_FLASH_SIZE GREATER CCCD_FLASH_SIZE)
    message(FATAL_ERROR "Firmware image exceeds the flash address window")
  endif()
  set(image_size ${CCCD_FIRMWARE_FLASH_SIZE})
endif()
configure_file(device/cccd.ld.in "${generated}/firmware.ld" @ONLY)
configure_file(device/dt_uart.h "${generated}/hw/top/dt/uart.h" COPYONLY)

set(flash_driver drivers/hal/src/cccd_hal_flash.c)
add_executable(${firmware_target}
  drivers/hal/src/cccd_hal_aes.c
  drivers/hal/src/cccd_hal_csrng.c
  drivers/hal/src/cccd_hal_edn.c
  drivers/hal/src/cccd_hal_entropy_src.c
  ${flash_driver}
  drivers/hal/src/cccd_hal_hmac.c
  drivers/hal/src/cccd_hal_kmac.c
  drivers/hal/src/cccd_hal_uart.c
  "${CCCD_FIRMWARE_SOURCE}"
  "${opentitan_dir}/sw/device/lib/dif/autogen/dif_uart_autogen.c"
  "${opentitan_dir}/sw/device/lib/base/math.c"
  "${opentitan_dir}/sw/device/lib/dif/dif_uart.c"
)
add_executable(boot_rom boot_rom.c ${flash_driver})
function(configure_image target script)
  target_sources(${target} PRIVATE device/startup_cccd.S device/system_cccd.c)
  set_target_properties(${target} PROPERTIES SUFFIX ".elf")
  target_include_directories(${target} PRIVATE
    "${opentitan_dir}" "${generated}" drivers/hal/include
    "${opentitan_dir}/sw/device/lib/base/freestanding"
    "${opentitan_dir}/sw/device/lib/dif")
  set(riscv_flags -march=rv32imc_zicsr -mabi=ilp32)
  target_compile_options(${target} PRIVATE
    ${riscv_flags} -Os -ffreestanding -ffunction-sections -fdata-sections)
  target_link_options(${target} PRIVATE
    ${riscv_flags} "--ld-path=${CCCD_RISCV_LLD}" -nostdlib -Wl,--gc-sections "-T${script}")
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${script}")
endfunction()
configure_image(boot_rom "${generated}/boot_rom.ld")
configure_image(${firmware_target} "${generated}/firmware.ld")

set(rom "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.vmem")
set(boot_binary "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.bin")
set(flash "${CMAKE_CURRENT_BINARY_DIR}/${firmware_target}.bin")
add_custom_command(
  OUTPUT "${rom}"
  BYPRODUCTS "${boot_binary}"
  COMMAND ${CCCD_OBJCOPY_COMMAND} -O binary "$<TARGET_FILE:boot_rom>" "${boot_binary}"
  COMMAND "${CCCD_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/bin_to_vmem.py" "${boot_binary}" "${rom}"
  DEPENDS boot_rom bin_to_vmem.py
  VERBATIM)
add_custom_command(
  OUTPUT "${flash}"
  COMMAND ${CCCD_OBJCOPY_COMMAND} -O binary "$<TARGET_FILE:${firmware_target}>" "${flash}"
  DEPENDS ${firmware_target}
  VERBATIM)
add_custom_target(boot_images ALL DEPENDS "${rom}" "${flash}")
