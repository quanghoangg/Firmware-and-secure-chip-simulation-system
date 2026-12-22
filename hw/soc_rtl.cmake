include("${CMAKE_CURRENT_LIST_DIR}/../cmake/cccd-rtl.cmake")

get_filename_component(_cccd_hw_dir "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)

set(CCCD_SOC_RTL_SOURCES
  ${CCCD_RTL_LINTS}
  ${CCCD_RTL_PACKAGES}
  "${_cccd_hw_dir}/rtl/cccd_soc_pkg.sv"
  "${_cccd_hw_dir}/rtl/cccd_bus.sv"
  "${_cccd_hw_dir}/rtl/cccd_iso7816.sv"
  "${_cccd_hw_dir}/rtl/cccd_iso7816_serial.sv"
  "${_cccd_hw_dir}/rtl/cccd_iso14443_phy.sv"
  "${_cccd_hw_dir}/rtl/cccd_iso14443_anticoll.sv"
  "${_cccd_hw_dir}/rtl/cccd_iso14443.sv"
  ${CCCD_RTL_SOURCES}
  "${_cccd_hw_dir}/rtl/cccd_mont_mul256.sv"
  "${_cccd_hw_dir}/rtl/cccd_mont.sv"
  "${_cccd_hw_dir}/rtl/cccd_boot_ctrl.sv"
  "${_cccd_hw_dir}/rtl/cccd_top.sv"
)

set(CCCD_SOC_VERILATOR_ARGS ${CCCD_RTL_ARGS})

unset(_cccd_hw_dir)
