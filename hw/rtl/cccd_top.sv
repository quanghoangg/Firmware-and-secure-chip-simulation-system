module cccd_top (
  input logic clk_i,
  input logic rst_ni,
  input logic uart_rx_i,
  output logic uart_tx_o,
  input logic uart1_rx_i,
  output logic uart1_tx_o,
  input logic boot_mode_i,
  input logic card_clk_i,
  input logic card_rst_ni,
  input logic card_io_i,
  output logic card_io_o,
  output logic card_io_en_o,
  input logic rf_clk_i,
  input logic rf_field_i,
  input logic rf_rx_i,
  output logic rf_tx_o,
  input logic entropy_rng_valid_i,
  input logic [3:0] entropy_rng_bits_i,
  output logic entropy_rng_enable_o,
  output logic cpu_fault_o
);
  import cccd_soc_pkg::*;
  import ibex_pkg::*;
  import prim_mubi_pkg::*;
  import tlul_pkg::*;

  tl_h2d_t host_request [2], device_request [NumDevices];
  tl_d2h_t host_response [2], device_response [NumDevices];

  logic [1:0] cpu_req, cpu_gnt, cpu_valid, cpu_err, tl_integrity_error;
  logic [31:0] cpu_addr [2], cpu_wdata [2], cpu_rdata [2];
  logic [6:0] cpu_rdata_integrity [2];
  logic [3:0] cpu_be [2];
  logic [1:0] cpu_we;
  logic cpu_internal_fault, cpu_bus_fault, cpu_double_fault;

  assign cpu_we[0] = 1'b0;
  assign cpu_wdata[0] = '0;
  assign cpu_be[0] = '1;
  assign cpu_fault_o = cpu_internal_fault | cpu_bus_fault | cpu_double_fault |
                       (|tl_integrity_error);

  ibex_top #(.PMPEnable(1'b1)) u_cpu (
    .clk_i, .rst_ni,
    .test_en_i(1'b0),
    .ram_cfg_icache_tag_i('0), .ram_cfg_icache_tag_o(),
    .ram_cfg_icache_data_i('0), .ram_cfg_icache_data_o(),
    .cheriot_enable_i(IbexMuBiOff),
    .hart_id_i('0), .boot_addr_i(RomBase),
    .trvk_heap_base_addr_i('0),
    .instr_req_o(cpu_req[0]), .instr_gnt_i(cpu_gnt[0]),
    .instr_rvalid_i(cpu_valid[0]), .instr_addr_o(cpu_addr[0]), .instr_rdata_i(cpu_rdata[0]),
    .instr_rdata_intg_i(cpu_rdata_integrity[0]), .instr_err_i(cpu_err[0]),
    .data_req_o(cpu_req[1]), .data_gnt_i(cpu_gnt[1]), .data_rvalid_i(cpu_valid[1]),
    .data_we_o(cpu_we[1]), .data_be_o(cpu_be[1]), .data_addr_o(cpu_addr[1]),
    .data_wdata_o(cpu_wdata[1]), .data_rdata_i(cpu_rdata[1]),
    .data_wdata_intg_o(), .data_tag_o(),
    .data_rdata_intg_i(cpu_rdata_integrity[1]), .data_tag_i(1'b0), .data_err_i(cpu_err[1]),
    .trvk_revbm_req_o(), .trvk_revbm_gnt_i(1'b0), .trvk_revbm_rvalid_i(1'b0),
    .trvk_revbm_addr_o(),
    .trvk_revbm_rdata_i('0), .trvk_revbm_rdata_intg_i('0), .trvk_revbm_err_i(1'b0),
    .irq_software_i(1'b0), .irq_timer_i(1'b0), .irq_external_i(1'b0),
    .irq_fast_i('0), .irq_nm_i(1'b0),
    .scramble_key_valid_i(1'b0), .scramble_key_i('0), .scramble_nonce_i('0), .scramble_req_o(),
    .debug_req_i(1'b0), .crash_dump_o(), .double_fault_seen_o(cpu_double_fault),
    .fetch_enable_i(IbexMuBiOn), .mcounteren_writable_i(IbexMuBiOff),
    .alert_minor_o(), .core_sleep_o(),
    .alert_major_internal_o(cpu_internal_fault), .alert_major_bus_o(cpu_bus_fault),
    .scan_rst_ni(1'b1), .lockstep_cmp_en_o(),
    .data_req_shadow_o(), .data_we_shadow_o(), .data_be_shadow_o(),
    .data_addr_shadow_o(), .data_wdata_shadow_o(), .data_wdata_intg_shadow_o(),
    .instr_req_shadow_o(), .instr_addr_shadow_o()
  );

  for (genvar port_id = 0; port_id < 2; port_id++) begin : gen_host
    tlul_adapter_host #(
      .EnableDataIntgGen(1'b1),
      .EnableRspDataIntgCheck(1'b1)
    ) u_host (
      .clk_i, .rst_ni,
      .req_i(cpu_req[port_id]), .gnt_o(cpu_gnt[port_id]),
      .addr_i(cpu_addr[port_id]), .we_i(cpu_we[port_id]), .wdata_i(cpu_wdata[port_id]),
      .wdata_intg_i('0), .be_i(cpu_be[port_id]), .user_rsvd_i('0),
      .instr_type_i(port_id == 0 ? MuBi4True : MuBi4False),
      .valid_o(cpu_valid[port_id]), .rdata_o(cpu_rdata[port_id]),
      .rdata_intg_o(cpu_rdata_integrity[port_id]), .err_o(cpu_err[port_id]),
      .intg_err_o(tl_integrity_error[port_id]),
      .tl_o(host_request[port_id]), .tl_i(host_response[port_id])
    );
  end

  cccd_bus u_bus (
    .clk_i, .rst_ni,
    .host_i(host_request), .host_o(host_response),
    .device_o(device_request), .device_i(device_response)
  );

  cccd_iso7816 u_iso7816 (
    .clk_i, .rst_ni, .tl_i(device_request[Iso7816Device]), .tl_o(device_response[Iso7816Device]),
    .card_clk_i, .card_rst_ni, .card_io_i, .card_io_o, .card_io_en_o
  );

  cccd_iso14443 u_iso14443 (
    .clk_i, .rst_ni, .tl_i(device_request[Iso14443Device]), .tl_o(device_response[Iso14443Device]),
    .rf_clk_i, .rf_field_i, .rf_rx_i, .rf_tx_o
  );

  cccd_mont u_mont (
    .clk_i, .rst_ni, .tl_i(device_request[MontDevice]), .tl_o(device_response[MontDevice])
  );

  localparam int RomWords = RomSize / 4;
  logic rom_req, rom_valid;
  logic [$clog2(RomWords)-1:0] rom_address;
  logic [31:0] rom_data;

  tlul_adapter_sram #(
    .SramAw($clog2(RomWords)), .SramBusBankAW($clog2(RomWords)), .SramDepth(RomWords),
    .ErrOnWrite(1'b1), .CmdIntgCheck(1'b1),
    .EnableRspIntgGen(1'b1), .EnableDataIntgGen(1'b1)
  ) u_rom_adapter (
    .clk_i, .rst_ni, .tl_i(device_request[0]), .tl_o(device_response[0]),
    .en_ifetch_i(MuBi4True), .req_o(rom_req), .gnt_i(1'b1), .addr_o(rom_address),
    .req_type_o(), .we_o(), .wdata_o(), .wmask_o(), .intg_error_o(), .user_rsvd_o(),
    .rdata_i(rom_data), .rvalid_i(rom_valid), .rerror_i('0),
    .compound_txn_in_progress_o(), .readback_error_o(),
    .readback_en_i(MuBi4False), .wr_collision_i(1'b0), .write_pending_i(1'b0)
  );

  prim_rom #(.Depth(RomWords)) u_rom (
    .clk_i, .rst_ni, .req_i(rom_req), .addr_i(rom_address),
    .rvalid_o(rom_valid), .rdata_o(rom_data), .cfg_i('0), .cfg_o()
  );

  localparam int SramWords = SramSize / 4;
  logic sram_req, sram_write, sram_valid;
  logic [$clog2(SramWords)-1:0] sram_address;
  logic [31:0] sram_wdata, sram_mask, sram_rdata;

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) sram_valid <= 1'b0;
    else sram_valid <= sram_req && !sram_write;
  end

  tlul_adapter_sram #(
    .SramAw($clog2(SramWords)), .SramBusBankAW($clog2(SramWords)), .SramDepth(SramWords),
    .CmdIntgCheck(1'b1), .EnableRspIntgGen(1'b1), .EnableDataIntgGen(1'b1)
  ) u_sram_adapter (
    .clk_i, .rst_ni, .tl_i(device_request[1]), .tl_o(device_response[1]),
    .en_ifetch_i(MuBi4False), .req_o(sram_req), .gnt_i(1'b1),
    .we_o(sram_write), .addr_o(sram_address), .wdata_o(sram_wdata), .wmask_o(sram_mask),
    .req_type_o(), .intg_error_o(), .user_rsvd_o(),
    .rdata_i(sram_rdata), .rvalid_i(sram_valid), .rerror_i('0),
    .compound_txn_in_progress_o(), .readback_error_o(),
    .readback_en_i(MuBi4False), .wr_collision_i(1'b0), .write_pending_i(1'b0)
  );

  prim_ram_1p #(.Depth(SramWords), .DataBitsPerMask(8)) u_sram (
    .clk_i, .rst_ni, .req_i(sram_req), .write_i(sram_write), .addr_i(sram_address),
    .wdata_i(sram_wdata), .wmask_i(sram_mask), .rdata_o(sram_rdata), .cfg_i('0), .cfg_o()
  );

  // The generic macro stores plaintext. Complete its OTP initialization handshake
  // with zero keys, with seed provisioning and scrambling disabled on this SoC.
  otp_ctrl_pkg::nvm_otp_key_req_t flash_key_req;
  otp_ctrl_pkg::nvm_otp_key_rsp_t flash_key_rsp;
  assign flash_key_rsp = '{addr_ack: flash_key_req.addr_req, data_ack: flash_key_req.data_req,
                           default: '0};
  wire [1:0] flash_test_mode;
  wire flash_test_voltage;
  flash_ctrl #(.SecScrambleEn(1'b0), .AlertAsyncOn('0)) u_flash_ctrl (
    .clk_i, .rst_ni, .rst_shadowed_ni(rst_ni), .clk_otp_i(clk_i), .rst_otp_ni(rst_ni),
    .core_tl_i(device_request[FlashCtrlDevice]), .core_tl_o(device_response[FlashCtrlDevice]),
    .mem_tl_i(device_request[FlashMemDevice]), .mem_tl_o(device_response[FlashMemDevice]),
    .prim_tl_i(tlul_pkg::TL_H2D_DEFAULT), .prim_tl_o(),
    .otp_o(flash_key_req), .otp_i(flash_key_rsp), .pwrmgr_o(), .keymgr_o(),
    .lc_creator_seed_sw_rw_en_i(lc_ctrl_pkg::Off), .lc_owner_seed_sw_rw_en_i(lc_ctrl_pkg::Off),
    .lc_iso_part_sw_rd_en_i(lc_ctrl_pkg::Off), .lc_iso_part_sw_wr_en_i(lc_ctrl_pkg::Off),
    .lc_seed_hw_rd_en_i(lc_ctrl_pkg::Off), .lc_escalate_en_i(lc_ctrl_pkg::Off),
    .lc_nvm_debug_en_i(lc_ctrl_pkg::Off), .rma_req_i(lc_ctrl_pkg::Off),
    .rma_seed_i('0), .rma_ack_o(),
    .cio_tck_i(1'b0), .cio_tms_i(1'b0), .cio_tdi_i(1'b0), .cio_tdo_en_o(), .cio_tdo_o(),
    .intr_corr_err_o(), .intr_prog_empty_o(), .intr_prog_lvl_o(), .intr_rd_full_o(),
    .intr_rd_lvl_o(), .intr_op_done_o(),
    .alert_rx_i({flash_ctrl_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .obs_ctrl_i('0), .fla_obs_o(), .scan_en_i(1'b0), .scanmode_i(MuBi4False),
    .scan_rst_ni(1'b1), .flash_bist_enable_i(MuBi4False),
    .flash_power_down_h_i(1'b0), .flash_power_ready_h_i(1'b1),
    .flash_test_mode_a_io(flash_test_mode), .flash_test_voltage_h_io(flash_test_voltage)
  );

  uart #(.AlertAsyncOn('0)) u_uart (
    .clk_i, .rst_ni,
    .tl_i(device_request[2]), .tl_o(device_response[2]),
    .alert_rx_i({uart_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .racl_policies_i('0), .racl_error_o(), .lsio_trigger_o(),
    .cio_rx_i(uart_rx_i), .cio_tx_o(uart_tx_o), .cio_tx_en_o(),
    .intr_tx_watermark_o(), .intr_tx_empty_o(), .intr_tx_done_o(),
    .intr_rx_watermark_o(), .intr_rx_overflow_o(), .intr_rx_frame_err_o(),
    .intr_rx_break_err_o(), .intr_rx_timeout_o(), .intr_rx_parity_err_o()
  );

  uart #(.AlertAsyncOn('0)) u_uart1 (
    .clk_i, .rst_ni,
    .tl_i(device_request[Uart1Device]), .tl_o(device_response[Uart1Device]),
    .alert_rx_i({uart_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .racl_policies_i('0), .racl_error_o(), .lsio_trigger_o(),
    .cio_rx_i(uart1_rx_i), .cio_tx_o(uart1_tx_o), .cio_tx_en_o(),
    .intr_tx_watermark_o(), .intr_tx_empty_o(), .intr_tx_done_o(),
    .intr_rx_watermark_o(), .intr_rx_overflow_o(), .intr_rx_frame_err_o(),
    .intr_rx_break_err_o(), .intr_rx_timeout_o(), .intr_rx_parity_err_o()
  );

  logic [7:0] boot_ctrl_addr;
  logic boot_ctrl_re, boot_ctrl_we, boot_ctrl_err;
  logic [31:0] boot_ctrl_rdata;

  tlul_adapter_reg #(
    .RegAw(8), .CmdIntgCheck(1'b1), .EnableRspIntgGen(1'b1), .EnableDataIntgGen(1'b1)
  ) u_boot_ctrl (
    .clk_i, .rst_ni,
    .tl_i(device_request[BootCtrlDevice]), .tl_o(device_response[BootCtrlDevice]),
    .en_ifetch_i(MuBi4False), .intg_error_o(),
    .re_o(boot_ctrl_re), .we_o(boot_ctrl_we), .addr_o(boot_ctrl_addr),
    .wdata_o(), .be_o(), .busy_i(1'b0),
    .rdata_i(boot_ctrl_rdata), .error_i(boot_ctrl_err)
  );

  assign boot_ctrl_err = boot_ctrl_we || (boot_ctrl_re && boot_ctrl_addr != 8'h00);
  assign boot_ctrl_rdata = (boot_ctrl_addr == 8'h00) ? {31'b0, boot_mode_i} : 32'b0;

  edn_pkg::edn_req_t [NumEdnEndpoints-1:0] entropy_request;
  edn_pkg::edn_rsp_t [NumEdnEndpoints-1:0] entropy_response;

  aes #(.AlertAsyncOn('0)) u_aes (
    .clk_i, .rst_ni, .rst_shadowed_ni(rst_ni),
    .idle_o(), .output_valid_o(), .input_ready_o(),
    .lc_escalate_en_i(lc_ctrl_pkg::Off),
    .clk_edn_i(clk_i), .rst_edn_ni(rst_ni),
    .edn_o(entropy_request[EdnAesEndpoint]), .edn_i(entropy_response[EdnAesEndpoint]),
    .keymgr_key_i(keymgr_dpe_pkg::HW_KEY_REQ_DEFAULT),
    .tl_i(device_request[3]), .tl_o(device_response[3]),
    .alert_rx_i({aes_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o()
  );

  hmac #(.AlertAsyncOn('0)) u_hmac (
    .clk_i, .rst_ni,
    .tl_i(device_request[HmacDevice]), .tl_o(device_response[HmacDevice]),
    .alert_rx_i({hmac_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .keymgr_key_i(keymgr_dpe_pkg::WIDE_HW_KEY_REQ_DEFAULT),
    .intr_hmac_done_o(), .intr_fifo_empty_o(), .intr_hmac_err_o(), .idle_o()
  );

  // OTBN is the fourth application endpoint in OpenTitan's default KMAC map.
  kmac_pkg::app_req_t [3:0] kmac_app_req;
  kmac_pkg::app_rsp_t [3:0] kmac_app_rsp;
  assign kmac_app_req[2:0] = '0;

  // The VP models OTP's handshake with fixed scrambling material.
  otp_ctrl_pkg::otbn_otp_key_req_t otbn_key_req;
  otp_ctrl_pkg::otbn_otp_key_rsp_t otbn_key_rsp;
  assign otbn_key_rsp = '{ack: otbn_key_req.req, key: otbn_pkg::RndCnstOtbnKeyDefault,
                          nonce: otbn_pkg::RndCnstOtbnNonceDefault, seed_valid: 1'b1};

  otbn #(.AlertAsyncOn('0)) u_otbn (
    .clk_i, .rst_ni,
    .tl_i(device_request[OtbnDevice]), .tl_o(device_response[OtbnDevice]),
    .idle_o(), .intr_done_o(),
    .alert_rx_i({otbn_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .lc_escalate_en_i(lc_ctrl_pkg::Off), .lc_rma_req_i(lc_ctrl_pkg::Off), .lc_rma_ack_o(),
    .ram_cfg_imem_i(prim_ram_1p_pkg::RAM_1P_CFG_REQ_DEFAULT),
    .ram_cfg_dmem_i(prim_ram_1p_pkg::RAM_1P_CFG_REQ_DEFAULT),
    .ram_cfg_imem_o(), .ram_cfg_dmem_o(),
    .clk_edn_i(clk_i), .rst_edn_ni(rst_ni),
    .edn_rnd_o(entropy_request[EdnOtbnRndEndpoint]), .edn_rnd_i(entropy_response[EdnOtbnRndEndpoint]),
    .edn_urnd_o(entropy_request[EdnOtbnUrndEndpoint]),
    .edn_urnd_i(entropy_response[EdnOtbnUrndEndpoint]),
    .clk_otp_i(clk_i), .rst_otp_ni(rst_ni), .otbn_otp_key_o(otbn_key_req),
    .otbn_otp_key_i(otbn_key_rsp), .keymgr_key_i(keymgr_dpe_pkg::WIDE_HW_KEY_REQ_DEFAULT),
    .kmac_app_o(kmac_app_req[3]), .kmac_app_i(kmac_app_rsp[3]),
    .keymgr_app_i('0), .keymgr_app_o(), .keymgr_sensitive_key_i(MuBi4False)
  );

  kmac #(.AlertAsyncOn('0)) u_kmac (
    .clk_i, .rst_ni, .rst_shadowed_ni(rst_ni),
    .clk_edn_i(clk_i), .rst_edn_ni(rst_ni),
    .tl_i(device_request[KmacDevice]), .tl_o(device_response[KmacDevice]),
    .alert_rx_i({kmac_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .keymgr_key_i(keymgr_dpe_pkg::HW_KEY_REQ_DEFAULT),
    .app_i(kmac_app_req), .app_o(kmac_app_rsp),
    .entropy_o(entropy_request[EdnKmacEndpoint]),
    .entropy_i(entropy_response[EdnKmacEndpoint]),
    .lc_escalate_en_i(lc_ctrl_pkg::Off),
    .intr_kmac_done_o(), .intr_fifo_empty_o(), .intr_kmac_err_o(), .en_masking_o(), .idle_o()
  );

  entropy_src_pkg::entropy_src_hw_if_req_t entropy_src_request;
  entropy_src_pkg::entropy_src_hw_if_rsp_t entropy_src_response;

  entropy_src #(.AlertAsyncOn('0)) u_entropy_src (
    .clk_i, .rst_ni,
    .tl_i(device_request[EntropySrcDevice]), .tl_o(device_response[EntropySrcDevice]),
    .rng_fips_o(),
    .entropy_src_hw_if_i(entropy_src_request), .entropy_src_hw_if_o(entropy_src_response),
    .entropy_src_rng_enable_o(entropy_rng_enable_o),
    .entropy_src_rng_valid_i(entropy_rng_valid_i), .entropy_src_rng_bits_i(entropy_rng_bits_i),
    .entropy_src_xht_valid_o(), .entropy_src_xht_bits_o(), .entropy_src_xht_bit_sel_o(),
    .entropy_src_xht_health_test_window_o(), .entropy_src_xht_meta_o(),
    .entropy_src_xht_meta_i(entropy_src_pkg::ENTROPY_SRC_XHT_META_RSP_DEFAULT),
    .alert_rx_i({entropy_src_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}),
    .alert_tx_o(), .intr_es_entropy_valid_o(), .intr_es_health_test_failed_o(),
    .intr_es_observe_fifo_ready_o(), .intr_es_fatal_err_o()
  );

  csrng_pkg::csrng_req_t [csrng_reg_pkg::NumApps-2:0] csrng_request;
  csrng_pkg::csrng_rsp_t [csrng_reg_pkg::NumApps-2:0] csrng_response;

  for (genvar app = 1; app < csrng_reg_pkg::NumApps - 1; app++) begin : gen_unused_csrng_app
    assign csrng_request[app] = csrng_pkg::CSRNG_REQ_DEFAULT;
  end

  csrng #(.AlertAsyncOn('0)) u_csrng (
    .clk_i, .rst_ni,
    .tl_i(device_request[CsrngDevice]), .tl_o(device_response[CsrngDevice]),
    .lc_hw_debug_en_i(lc_ctrl_pkg::Off),
    .entropy_src_hw_if_o(entropy_src_request), .entropy_src_hw_if_i(entropy_src_response),
    .csrng_cmd_i(csrng_request), .csrng_cmd_o(csrng_response),
    .alert_rx_i({csrng_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .intr_cs_cmd_req_done_o(), .intr_cs_entropy_req_o(), .intr_cs_hw_inst_exc_o(),
    .intr_cs_fatal_err_o()
  );

  edn #(.NumEndPoints(NumEdnEndpoints), .AlertAsyncOn('0)) u_edn (
    .clk_i, .rst_ni,
    .tl_i(device_request[EdnDevice]), .tl_o(device_response[EdnDevice]),
    .edn_i(entropy_request), .edn_o(entropy_response),
    .csrng_cmd_o(csrng_request[0]), .csrng_cmd_i(csrng_response[0]),
    .alert_rx_i({edn_reg_pkg::NumAlerts{prim_alert_pkg::ALERT_RX_DEFAULT}}), .alert_tx_o(),
    .intr_edn_cmd_req_done_o(), .intr_edn_fatal_err_o()
  );
endmodule
