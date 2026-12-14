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

foreach(name IN ITEMS ROM_BASE ROM_SIZE SRAM_BASE SRAM_SIZE UART0_BASE UART0_SIZE
    FLASH_BASE FLASH_SIZE FLASH_CTRL_BASE FLASH_CTRL_SIZE OTBN_BASE OTBN_SIZE
    ISO7816_BASE ISO7816_SIZE MONT_BASE MONT_SIZE
    AES_BASE AES_SIZE HMAC_BASE HMAC_SIZE KMAC_BASE KMAC_SIZE
    ENTROPY_SRC_BASE ENTROPY_SRC_SIZE CSRNG_BASE CSRNG_SIZE EDN_BASE EDN_SIZE)
  math(EXPR CCCD_${name}_DEC "${CCCD_${name}}")
endforeach()
configure_file(../hw/rtl/cccd_soc_pkg.sv.in cccd_soc_pkg.sv @ONLY)

set(embedded_rom "${CMAKE_CURRENT_BINARY_DIR}/boot_rom.cpp")
set(embed_tool "${CMAKE_CURRENT_SOURCE_DIR}/embed_boot_rom.py")
add_custom_command(
  OUTPUT "${embedded_rom}"
  COMMAND "${Python3_EXECUTABLE}" "${embed_tool}"
    "${CCCD_ROM_BINARY}" "${embedded_rom}" "${CCCD_ROM_SIZE_DEC}"
  DEPENDS "${CCCD_ROM_BINARY}" "${embed_tool}"
  VERBATIM)

add_executable(cccd-vp src/main.cpp src/uart_pty.cpp "${embedded_rom}")
target_compile_features(cccd-vp PRIVATE cxx_std_17)
target_link_libraries(cccd-vp PRIVATE util)
target_compile_definitions(cccd-vp PRIVATE
  "CCCD_DEFAULT_FLASH=\"${CCCD_FLASH}\""
  "CCCD_DEFAULT_LOG=\"${CMAKE_BINARY_DIR}/uart0.log\"")
add_dependencies(cccd-vp cccd_firmware)

if(CCCD_FIRMWARE_NAME STREQUAL "iso7816_contact")
  target_sources(cccd-vp PRIVATE src/iso7816_reader.cpp)
  target_compile_definitions(cccd-vp PRIVATE CCCD_ISO7816_READER=1)
endif()

if(CCCD_FIRMWARE_NAME STREQUAL "aes")
  set(aes_trace_arg +define+CCCD_AES_ROUND_TRACE)
endif()

verilate(cccd-vp
  PREFIX Vvp_top
  TOP_MODULE vp_top
  SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/rtl/opentitan.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/top_englishbreakfast/ip_autogen/flash_ctrl/lint/flash_ctrl.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/otbn/lint/otbn.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/aes/lint/aes.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/hmac/lint/hmac.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/csrng/lint/csrng.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/kmac/lint/kmac.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/kmac/lint/sha3.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/prim/lint/prim_arbiter.vlt"
    "${CCCD_OPENTITAN_DIR}/hw/ip/prim/lint/prim_sum_tree.vlt"
    ${OPENTITAN_RTL_PACKAGES}
    "${CMAKE_CURRENT_BINARY_DIR}/cccd_soc_pkg.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_bus.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso7816.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_iso7816_serial.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/adder32.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/shl32.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/shr32.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/blockmem1r1w.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/blockmem2r1w.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/blockmem2r1wptr.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/blockmem2rptr1w.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/residue.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/montprod.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/modexp_core.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/modexp/src/rtl/modexp.v"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_mont_mul256.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_mont.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/../hw/rtl/cccd_top.sv"
    "${CCCD_OPENTITAN_DIR}/hw/dv/dpi/uartdpi/uartdpi.sv"
    "${CMAKE_CURRENT_SOURCE_DIR}/rtl/vp_top.sv"
  VERILATOR_ARGS
    ${OPENTITAN_RTL_ARGS}
    ${aes_trace_arg}
)

add_custom_target(run_vp
  COMMAND "$<TARGET_FILE:cccd-vp>"
  DEPENDS cccd-vp
  USES_TERMINAL
  VERBATIM
)

if(BUILD_TESTING AND CCCD_FIRMWARE_NAME STREQUAL "iso7816_contact")
  add_test(NAME cccd.iso7816_contact COMMAND "$<TARGET_FILE:cccd-vp>")
  set_tests_properties(cccd.iso7816_contact PROPERTIES TIMEOUT 180)
elseif(BUILD_TESTING AND NOT CCCD_SECURE_BOOT AND CCCD_FIRMWARE_NAME STREQUAL "uart_echo")
  add_test(NAME cccd.uart_echo
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/uart_echo.py"
      "$<TARGET_FILE:cccd-vp>")
  set_tests_properties(cccd.uart_echo PROPERTIES TIMEOUT 20)
elseif(BUILD_TESTING AND NOT CCCD_SECURE_BOOT AND CCCD_FIRMWARE_NAME STREQUAL "sha256")
  add_test(NAME cccd.sha256
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/sha256.py"
      "$<TARGET_FILE:cccd-vp>")
  set_tests_properties(cccd.sha256 PROPERTIES TIMEOUT 900)
elseif(BUILD_TESTING AND NOT CCCD_SECURE_BOOT AND CCCD_FIRMWARE_NAME STREQUAL "montgomery")
  add_test(NAME cccd.montgomery
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/montgomery.py"
      "$<TARGET_FILE:cccd-vp>")
  set_tests_properties(cccd.montgomery PROPERTIES TIMEOUT 780)
endif()
