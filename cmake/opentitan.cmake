get_filename_component(HONHON_OPENTITAN_DIR
  "${CMAKE_CURRENT_LIST_DIR}/../third_party/opentitan" ABSOLUTE)

set(_prim "hw/ip/prim/rtl")
set(_generic "hw/ip/prim_generic/rtl")
set(_tlul "hw/ip/tlul/rtl")
set(_ibex "hw/vendor/lowrisc_ibex/rtl")
set(_uart "hw/ip/uart/rtl")
set(_aes "hw/ip/aes/rtl")
set(_hmac "hw/ip/hmac/rtl")
set(_kmac "hw/ip/kmac/rtl")
set(_entropy_src "hw/ip/entropy_src/rtl")
set(_csrng "hw/ip/csrng/rtl")
set(_edn "hw/ip/edn/rtl")

# Packages are compiled in dependency order. Verilator resolves RTL modules
# from the same IP directories below as it elaborates the design.
set(_packages
  "${_prim}/prim_util_pkg.sv"
  "${_prim}/prim_mubi_pkg.sv"
  "${_prim}/prim_secded_pkg.sv"
  "${_prim}/prim_alert_pkg.sv"
  "${_prim}/prim_count_pkg.sv"
  "${_prim}/prim_subreg_pkg.sv"
  "${_prim}/prim_cipher_pkg.sv"
  "${_prim}/prim_trivium_pkg.sv"
  "${_prim}/prim_sha2_pkg.sv"
  "${_generic}/prim_pkg.sv"
  "${_generic}/prim_ram_1p_pkg.sv"
  "${_generic}/prim_rom_pkg.sv"
  "hw/top_earlgrey/rtl/top_pkg.sv"
  "${_tlul}/tlul_pkg.sv"
  "hw/top_earlgrey/rtl/autogen/top_racl_pkg.sv"
  "${_uart}/uart_reg_pkg.sv"
  "hw/ip/lc_ctrl/rtl/lc_ctrl_state_pkg.sv"
  "hw/ip/lc_ctrl/rtl/lc_ctrl_reg_pkg.sv"
  "hw/ip/lc_ctrl/rtl/lc_ctrl_pkg.sv"
  "${_kmac}/sha3_pkg.sv"
  "${_kmac}/kmac_pkg.sv"
  "${_kmac}/kmac_reg_pkg.sv"
  "${_entropy_src}/entropy_src_pkg.sv"
  "${_entropy_src}/entropy_src_reg_pkg.sv"
  "${_entropy_src}/entropy_src_ack_sm_pkg.sv"
  "${_entropy_src}/entropy_src_main_sm_pkg.sv"
  "${_csrng}/csrng_reg_pkg.sv"
  "${_csrng}/csrng_pkg.sv"
  "${_edn}/edn_pkg.sv"
  "${_edn}/edn_reg_pkg.sv"
  "hw/ip/keymgr_dpe/rtl/keymgr_dpe_reg_pkg.sv"
  "hw/ip/keymgr_dpe/rtl/keymgr_dpe_pkg.sv"
  "${_aes}/aes_reg_pkg.sv"
  "${_aes}/aes_pkg.sv"
  "${_aes}/aes_sbox_canright_pkg.sv"
  "${_hmac}/hmac_reg_pkg.sv"
  "${_ibex}/ibex_pkg.sv"
  "${_ibex}/ibex_cheriot_pkg.sv"
)
list(TRANSFORM _packages PREPEND "${HONHON_OPENTITAN_DIR}/")
set(OPENTITAN_RTL_PACKAGES ${_packages})
foreach(directory IN ITEMS "${_prim}" "${_generic}" "${_tlul}" "${_ibex}" "${_uart}"
    "${_aes}" "${_hmac}" "${_kmac}" "${_entropy_src}" "${_csrng}" "${_edn}")
  list(APPEND OPENTITAN_RTL_ARGS -y "${HONHON_OPENTITAN_DIR}/${directory}"
    "-I${HONHON_OPENTITAN_DIR}/${directory}")
endforeach()
list(APPEND OPENTITAN_RTL_ARGS "-I${HONHON_OPENTITAN_DIR}/hw/dv/sv/dv_utils" +libext+.sv)
