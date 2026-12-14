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
math(EXPR manifest_offset "${CCCD_FLASH_SIZE} - ${CCCD_FLASH_PAGE_SIZE}")
if(CCCD_FIRMWARE_FLASH_SIZE)
  if(CCCD_FIRMWARE_FLASH_SIZE GREATER CCCD_FLASH_SIZE)
    message(FATAL_ERROR "Firmware image exceeds the flash address window")
  endif()
  set(image_size ${CCCD_FIRMWARE_FLASH_SIZE})
endif()
if(CCCD_SECURE_BOOT AND image_size GREATER manifest_offset)
  set(image_size ${manifest_offset})
endif()
configure_file(device/cccd.ld.in "${generated}/firmware.ld" @ONLY)
configure_file(device/dt_uart.h "${generated}/hw/top/dt/uart.h" COPYONLY)

add_executable(${firmware_target}
  drivers/hal/src/cccd_ecdsa_p256.c
  drivers/hal/src/cccd_hal_aes.c
  drivers/hal/src/cccd_hal_csrng.c
  drivers/hal/src/cccd_hal_edn.c
  drivers/hal/src/cccd_hal_entropy_src.c
  drivers/hal/src/cccd_hal_flash.c
  drivers/hal/src/cccd_hal_hmac.c
  drivers/hal/src/cccd_hal_iso7816.c
  drivers/hal/src/cccd_hal_kmac.c
  drivers/hal/src/cccd_hal_mont.c
  drivers/hal/src/cccd_hal_otbn.c
  drivers/hal/src/cccd_hal_uart.c
  drivers/hal/src/cccd_iso7816_t0.c
  "${CCCD_FIRMWARE_SOURCE}"
  "${opentitan_dir}/sw/device/lib/dif/autogen/dif_uart_autogen.c"
  "${opentitan_dir}/sw/device/lib/base/math.c"
  "${opentitan_dir}/sw/device/lib/dif/dif_uart.c"
)
add_executable(boot_rom boot_rom.c)
function(configure_image target script)
  target_sources(${target} PRIVATE device/startup_cccd.S device/system_cccd.c)
  set_target_properties(${target} PROPERTIES SUFFIX ".elf")
  target_include_directories(${target} PRIVATE
    "${opentitan_dir}" "${generated}" drivers/hal/include
    "${opentitan_dir}/sw/device/lib/base/freestanding"
    "${opentitan_dir}/sw/device/lib/dif")
  set(riscv_flags -march=rv32imc_zicsr_zifencei -mabi=ilp32)
  target_compile_options(${target} PRIVATE
    ${riscv_flags} -Os -ffreestanding -ffunction-sections -fdata-sections)
  target_link_options(${target} PRIVATE
    ${riscv_flags} "--ld-path=${CCCD_RISCV_LLD}" -nostdlib -Wl,--gc-sections "-T${script}")
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${script}")
endfunction()
configure_image(boot_rom "${generated}/boot_rom.ld")
configure_image(${firmware_target} "${generated}/firmware.ld")

if(CCCD_SECURE_BOOT)
  find_program(CCCD_OPENSSL openssl REQUIRED)
  set(sign_tool "${CMAKE_CURRENT_SOURCE_DIR}/sign_fw.py")
  if(CCCD_BOOT_SIGNING_KEY)
    set(sign_key "${CCCD_BOOT_SIGNING_KEY}")
  else()
    set(sign_key "${CMAKE_CURRENT_BINARY_DIR}/boot-test-key.pem")
    add_custom_command(
      OUTPUT "${sign_key}"
      COMMAND "${CCCD_OPENSSL}" genpkey -algorithm EC -pkeyopt ec_paramgen_curve:prime256v1
        -out "${sign_key}"
      VERBATIM)
  endif()
  set(boot_key "${generated}/boot_key.h")
  add_custom_command(
    OUTPUT "${boot_key}"
    COMMAND "${CCCD_PYTHON}" "${sign_tool}" --openssl "${CCCD_OPENSSL}"
      public-key "${sign_key}" "${boot_key}"
    DEPENDS "${sign_key}" "${sign_tool}"
    VERBATIM)
  target_sources(boot_rom PRIVATE secure_boot.c "${boot_key}")
  target_compile_definitions(boot_rom PRIVATE CCCD_SECURE_BOOT=1)
endif()

set(rom "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.vmem")
set(boot_binary "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.bin")
set(flash "${CMAKE_CURRENT_BINARY_DIR}/${firmware_target}.bin")
add_custom_command(
  OUTPUT "${boot_binary}" "${rom}"
  COMMAND ${CCCD_OBJCOPY_COMMAND} -O binary "$<TARGET_FILE:boot_rom>" "${boot_binary}"
  COMMAND "${CCCD_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/bin_to_vmem.py" "${boot_binary}" "${rom}"
  DEPENDS boot_rom bin_to_vmem.py
  VERBATIM)
add_custom_command(
  OUTPUT "${flash}"
  COMMAND ${CCCD_OBJCOPY_COMMAND} -O binary "$<TARGET_FILE:${firmware_target}>" "${flash}"
  DEPENDS ${firmware_target}
  VERBATIM)
if(CCCD_SECURE_BOOT)
  set(signed_flash "${CMAKE_CURRENT_BINARY_DIR}/${firmware_target}.signed.bin")
  add_custom_command(
    OUTPUT "${signed_flash}"
    COMMAND "${CCCD_PYTHON}" "${sign_tool}" --openssl "${CCCD_OPENSSL}"
      sign "${sign_key}" "${flash}" "${signed_flash}"
      --manifest-offset "${manifest_offset}" --entry-offset "${CCCD_ENTRY_OFFSET}"
    DEPENDS "${flash}" "${sign_key}" "${sign_tool}"
    VERBATIM)
  list(APPEND flash "${signed_flash}")
endif()
add_custom_target(boot_images ALL DEPENDS "${boot_binary}" "${rom}" ${flash})
