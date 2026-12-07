include("${CMAKE_CURRENT_LIST_DIR}/opentitan.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../hw/memory_map.cmake")
include(ExternalProject)
include(CTest)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(RISCV_TOOLCHAIN_ROOT "" CACHE PATH "LLVM installation prefix for the RV32 firmware")

function(cccd_add_example CCCD_FIRMWARE_NAME firmware_source)
  get_filename_component(cccd_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  set(firmware_dir "${CMAKE_CURRENT_BINARY_DIR}/sw")
  set(CCCD_ROM "${firmware_dir}/boot_rom.vmem")
  set(CCCD_FLASH "${firmware_dir}/${CCCD_FIRMWARE_NAME}.bin")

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
    BUILD_ALWAYS TRUE
    BUILD_BYPRODUCTS "${CCCD_ROM}" "${CCCD_FLASH}"
    INSTALL_COMMAND ""
  )

  add_subdirectory("${cccd_root}/vp" vp)
endfunction()
