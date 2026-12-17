get_filename_component(CCCD_ROOT_DIR
  "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CCCD_IP_DIR "${CCCD_ROOT_DIR}/hw/ip")

set(_prim "prim/rtl")
set(_generic "prim_generic/rtl")
set(_tlul "tlul/rtl")
set(_ibex "ibex/rtl")
set(_uart "uart/rtl")
set(_aes "aes/rtl")
set(_hmac "hmac/rtl")
set(_kmac "kmac/rtl")
set(_entropy_src "entropy_src/rtl")
set(_csrng "csrng/rtl")
set(_flash "flash_ctrl/rtl")
set(_edn "edn/rtl")
set(_otbn "otbn/rtl")
set(_modexp "modexp/rtl")
set(_support "support/rtl")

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
  "${_support}/top_pkg.sv"
  "${_tlul}/tlul_pkg.sv"
  "${_support}/top_racl_pkg.sv"
  "${_uart}/uart_reg_pkg.sv"
  "${_support}/lc_ctrl_state_pkg.sv"
  "${_support}/lc_ctrl_reg_pkg.sv"
  "${_support}/lc_ctrl_pkg.sv"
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
  "${_support}/keymgr_dpe_reg_pkg.sv"
  "${_support}/keymgr_dpe_pkg.sv"
  "${_aes}/aes_reg_pkg.sv"
  "${_aes}/aes_pkg.sv"
  "${_aes}/aes_sbox_canright_pkg.sv"
  "${_hmac}/hmac_reg_pkg.sv"
  "${_ibex}/ibex_pkg.sv"
  "${_ibex}/ibex_cheriot_pkg.sv"
  "${_generic}/prim_ram_2p_pkg.sv"
  "${_generic}/prim_ram_1r1w_pkg.sv"
  "${_support}/otp_ctrl_pkg.sv"
  "${_otbn}/otbn_reg_pkg.sv"
  "${_otbn}/otbn_pkg.sv"
  "${_support}/jtag_pkg.sv"
  "${_support}/pwrmgr_reg_pkg.sv"
  "${_support}/pwrmgr_pkg.sv"
  "${_support}/ast_pkg.sv"
  "${_flash}/flash_ctrl_pkg.sv"
  "${_flash}/flash_ctrl_reg_pkg.sv"
  "${_flash}/flash_ctrl_top_specific_pkg.sv"
  "${_flash}/flash_phy_pkg.sv"
)
list(TRANSFORM _packages PREPEND "${CCCD_IP_DIR}/")
set(CCCD_RTL_PACKAGES ${_packages})

set(_lints
  "flash_ctrl/lint/flash_ctrl.vlt"
  "otbn/lint/otbn.vlt"
  "aes/lint/aes.vlt"
  "hmac/lint/hmac.vlt"
  "csrng/lint/csrng.vlt"
  "kmac/lint/kmac.vlt"
  "kmac/lint/sha3.vlt"
  "prim/lint/prim_arbiter.vlt"
  "prim/lint/prim_sum_tree.vlt"
)
list(TRANSFORM _lints PREPEND "${CCCD_IP_DIR}/")
set(CCCD_RTL_LINTS ${_lints})

set(_sources
  "${_modexp}/adder32.v"
  "${_modexp}/shl32.v"
  "${_modexp}/shr32.v"
  "${_modexp}/blockmem1r1w.v"
  "${_modexp}/blockmem2r1w.v"
  "${_modexp}/blockmem2r1wptr.v"
  "${_modexp}/blockmem2rptr1w.v"
  "${_modexp}/residue.v"
  "${_modexp}/montprod.v"
  "${_modexp}/modexp_core.v"
  "${_modexp}/modexp.v"
)
list(TRANSFORM _sources PREPEND "${CCCD_IP_DIR}/")
set(CCCD_RTL_SOURCES ${_sources})

set(CCCD_RTL_ARGS "")
foreach(directory IN ITEMS "${_prim}" "${_generic}" "${_tlul}" "${_ibex}" "${_uart}"
    "${_aes}" "${_hmac}" "${_kmac}" "${_entropy_src}" "${_csrng}" "${_edn}" "${_flash}" "${_otbn}")
  list(APPEND CCCD_RTL_ARGS -y "${CCCD_IP_DIR}/${directory}"
    "-I${CCCD_IP_DIR}/${directory}")
endforeach()
list(APPEND CCCD_RTL_ARGS "-I${CCCD_ROOT_DIR}/vp/rtl/dv_utils" +libext+.sv)
