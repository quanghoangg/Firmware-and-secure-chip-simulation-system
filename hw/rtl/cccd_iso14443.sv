// ISO/IEC 14443A contactless smartcard peripheral (106 kbps PICC).
// Connects TL-UL register bus (clk_i) across clean CDC primitives to the
// 13.56 MHz RF PHY (cccd_iso14443_phy) and Layer 3 anticollision FSM
// (cccd_iso14443_anticoll).
module cccd_iso14443 (
  input  logic             clk_i,
  input  logic             rst_ni,
  input  tlul_pkg::tl_h2d_t tl_i,
  output tlul_pkg::tl_d2h_t tl_o,
  input  logic             rf_clk_i,
  input  logic             rf_field_i,
  input  logic             rf_rx_i,
  output logic             rf_tx_o
);

  // Register offsets (RegAw = 12)
  localparam logic [11:0] CtrlAddr      = 12'h000;
  localparam logic [11:0] StatusAddr    = 12'h004;
  localparam logic [11:0] AtqaAddr      = 12'h008;
  localparam logic [11:0] SakAddr       = 12'h00C;
  localparam logic [11:0] Uid0Addr      = 12'h010;
  localparam logic [11:0] Uid1Addr      = 12'h014;
  localparam logic [11:0] RxInfoAddr    = 12'h018;
  localparam logic [11:0] RxDataAddr    = 12'h01C;
  localparam logic [11:0] TxDataAddr    = 12'h020;
  localparam logic [11:0] TxCmdAddr     = 12'h024;
  localparam logic [11:0] FdtCyclesAddr = 12'h028;

  localparam int unsigned FifoDepth = 256;
  localparam int unsigned CfgWidth  = 84; // {uid1[23:0], uid0[31:0], sak[7:0], atqa[15:0], uid7, auto_crc, auto_anti, en}
  localparam int unsigned TxCmdW    = 21; // {tx_gen[2:0], tx_len[8:0], halt_after_tx, fdt_min_n[7:0]}
  localparam int unsigned RxMetaW   = 31; // {id[3:0], overrun, parity_err, crc_ok, last_bits[7:0], len[15:0]}

  // 3-bit Binary <-> Gray helpers for glitch-free tx_gen CDC
  function automatic logic [2:0] bin2gray3(input logic [2:0] b);
    return {b[2], b[2] ^ b[1], b[1] ^ b[0]};
  endfunction

  function automatic logic [2:0] gray2bin3(input logic [2:0] g);
    return {g[2], g[2] ^ g[1], g[2] ^ g[1] ^ g[0]};
  endfunction

  // ---------------------------------------------------------------------------
  // Reset & RF field synchronizers
  // ---------------------------------------------------------------------------
  logic rf_rst_n;
  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b0)
  ) u_rf_reset (
    .clk_i (rf_clk_i),
    .rst_ni(rst_ni),
    .d_i   (1'b1),
    .q_o   (rf_rst_n)
  );

  logic field_on_bus, field_on_bus_prev_q;
  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b0)
  ) u_field_sync_bus (
    .clk_i (clk_i),
    .rst_ni(rst_ni),
    .d_i   (rf_field_i),
    .q_o   (field_on_bus)
  );

  logic field_on_rf;
  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b0)
  ) u_field_sync_rf (
    .clk_i (rf_clk_i),
    .rst_ni(rf_rst_n),
    .d_i   (rf_field_i),
    .q_o   (field_on_rf)
  );

  // ---------------------------------------------------------------------------
  // TL-UL register adapter (clk_i domain)
  // ---------------------------------------------------------------------------
  logic [11:0] addr;
  logic        re, we, reg_error;
  logic [3:0]  be;
  logic [31:0] wdata, rdata;

  tlul_adapter_reg #(
    .RegAw            (12),
    .CmdIntgCheck     (1'b1),
    .EnableRspIntgGen (1'b1),
    .EnableDataIntgGen(1'b1)
  ) u_adapter (
    .clk_i,
    .rst_ni,
    .tl_i,
    .tl_o,
    .en_ifetch_i (prim_mubi_pkg::MuBi4False),
    .intg_error_o(),
    .re_o        (re),
    .we_o        (we),
    .addr_o      (addr),
    .wdata_o     (wdata),
    .be_o        (be),
    .busy_i      (1'b0),
    .rdata_i     (rdata),
    .error_i     (reg_error)
  );

  // ---------------------------------------------------------------------------
  // Bus-domain configuration and status registers
  // ---------------------------------------------------------------------------
  logic        ctrl_enable_q;
  logic        ctrl_auto_anticoll_q;
  logic        ctrl_auto_crc_tx_q;
  logic        ctrl_uid_7byte_q;
  logic [15:0] atqa_q;
  logic [7:0]  sak_q;
  logic [31:0] uid0_q;
  logic [23:0] uid1_q;

  logic        go_halt_tog_bus_q;
  logic [2:0]  tx_gen_bus_q;
  logic [8:0]  tx_queued_len_q;
  logic        tx_cmd_in_flight_q;

  // RX frame status & metadata in bus domain
  logic        rx_frame_ready_q;
  logic        rx_crc_ok_bus_q;
  logic        rx_parity_err_bus_q;
  logic        rx_overrun_bus_q;
  logic [15:0] rx_len_bus_q;
  logic [7:0]  rx_last_bits_bus_q;
  logic [3:0]  rx_active_id_q;
  logic        rx_flushing_q;
  logic [3:0]  rx_flush_id_q;

  // Synced RF status in bus domain
  logic [2:0]  state_bus_q;
  logic [31:0] fdt_cycles_bus_q;
  logic        tx_busy_bus;
  logic        tx_sw_done_tog_rf_q, tx_sw_done_tog_bus, tx_sw_done_prev_q;
  logic        tx_sw_done_pulse_bus;

  // FIFO signals
  logic        rx_fifo_wvalid_rf, rx_fifo_wready_rf;
  logic [11:0] rx_fifo_wdata_rf;
  logic        rx_fifo_rvalid_bus, rx_fifo_rready_bus;
  logic [11:0] rx_fifo_rdata_bus;

  logic        tx_fifo_wvalid_bus, tx_fifo_wready_bus;
  logic [10:0] tx_fifo_wdata_bus;
  logic        tx_fifo_rvalid_rf, tx_fifo_rready_rf;
  logic [10:0] tx_fifo_rdata_rf;

  // CDC handshake signals
  logic               cfg_dirty_q, cfg_req_q, cfg_src_ack, cfg_dst_req;
  logic [CfgWidth-1:0] cfg_snap_q, cfg_dst_data;

  logic               tx_cmd_req_q, tx_cmd_src_ack, tx_cmd_dst_req, tx_cmd_dst_ack;
  logic [TxCmdW-1:0]  tx_cmd_snap_q, tx_cmd_dst_data;

  logic               rx_meta_req_q, rx_meta_src_ack, rx_meta_dst_req, rx_meta_dst_ack;
  logic [RxMetaW-1:0] rx_meta_snap_q, rx_meta_dst_data;

  logic               state_req_q, state_src_ack, state_dst_req;
  logic [2:0]         state_sent_q, state_dst_data;

  logic               fdt_req_q, fdt_src_ack, fdt_dst_req;
  logic [31:0]        fdt_snap_q, fdt_dst_data;

  // Unpack RX metadata arriving in bus domain
  logic [3:0]  rx_meta_dst_id;
  logic        rx_meta_dst_overrun;
  logic        rx_meta_dst_parity_err;
  logic        rx_meta_dst_crc_ok;
  logic [7:0]  rx_meta_dst_last_bits;
  logic [15:0] rx_meta_dst_len;

  assign {rx_meta_dst_id, rx_meta_dst_overrun, rx_meta_dst_parity_err,
          rx_meta_dst_crc_ok, rx_meta_dst_last_bits, rx_meta_dst_len} = rx_meta_dst_data;

  logic [3:0] rx_rdata_tag;
  logic [7:0] rx_rdata_byte;
  assign rx_rdata_tag  = rx_fifo_rdata_bus[11:8];
  assign rx_rdata_byte = rx_fifo_rdata_bus[7:0];

  // Bus read/write decode
  logic read_addr_valid, write_addr_valid;
  always_comb begin
    read_addr_valid = 1'b0;
    case (addr)
      CtrlAddr, StatusAddr, AtqaAddr, SakAddr, Uid0Addr, Uid1Addr,
      RxInfoAddr, RxDataAddr, FdtCyclesAddr:
        read_addr_valid = 1'b1;
      default: ;
    endcase

    write_addr_valid = 1'b0;
    case (addr)
      CtrlAddr, AtqaAddr, SakAddr, Uid0Addr, Uid1Addr, TxDataAddr, TxCmdAddr:
        write_addr_valid = (be != 4'b0000);
      default: ;
    endcase
  end

  assign reg_error = (re && !read_addr_valid) || (we && !write_addr_valid);

  logic ctrl_clear_rx_wr, ctrl_clear_tx_wr, ctrl_go_halt_wr, tx_cmd_start_wr;
  assign ctrl_go_halt_wr  = we && (addr == CtrlAddr) && be[0] && wdata[4];
  assign ctrl_clear_rx_wr = we && (addr == CtrlAddr) && be[0] && wdata[5];
  assign ctrl_clear_tx_wr = we && (addr == CtrlAddr) && be[0] && wdata[6];
  assign tx_cmd_start_wr  = we && (addr == TxCmdAddr) && be[0] && wdata[0];

  logic cfg_reg_wr;
  assign cfg_reg_wr = we && (
    (addr == CtrlAddr && be[0]) ||
    (addr == AtqaAddr && (be[0] || be[1])) ||
    (addr == SakAddr  && be[0]) ||
    (addr == Uid0Addr && (be != 4'b0000)) ||
    (addr == Uid1Addr && (be[2:0] != 3'b000))
  );

  logic field_fell_bus;
  assign field_fell_bus = field_on_bus_prev_q && !field_on_bus;

  logic rx_sw_avail, rx_sw_pop, rx_flush_pop, rx_predrain_pop;
  assign rx_sw_avail     = rx_frame_ready_q && !rx_flushing_q && rx_fifo_rvalid_bus &&
                           (rx_rdata_tag == rx_active_id_q);
  assign rx_sw_pop       = re && (addr == RxDataAddr) && rx_sw_avail;
  assign rx_flush_pop    = rx_flushing_q && rx_fifo_rvalid_bus &&
                           (rx_rdata_tag == rx_flush_id_q);
  assign rx_predrain_pop = !rx_flushing_q && !rx_sw_pop && rx_meta_dst_req &&
                           rx_fifo_rvalid_bus && (rx_rdata_tag != rx_meta_dst_id);

  assign rx_fifo_rready_bus = rx_sw_pop || rx_flush_pop || rx_predrain_pop;

  assign rx_meta_dst_ack = rx_meta_dst_req && !rx_flushing_q && !rx_predrain_pop &&
                           !ctrl_clear_rx_wr && !tx_cmd_start_wr && !field_fell_bus &&
                           (!field_on_bus || (rx_meta_dst_len == 16'd0) ||
                            rx_meta_dst_overrun ||
                            (rx_fifo_rvalid_bus && (rx_rdata_tag == rx_meta_dst_id)));

  logic [2:0] effective_state_bus;
  assign effective_state_bus = (field_on_bus && ctrl_enable_q) ? state_bus_q : 3'd0;

  logic effective_tx_busy_bus;
  assign effective_tx_busy_bus = tx_cmd_in_flight_q || tx_cmd_req_q ||
                                 (field_on_bus && ctrl_enable_q && tx_busy_bus);

  always_comb begin
    rdata = 32'd0;
    case (addr)
      CtrlAddr: begin
        rdata = {28'd0, ctrl_uid_7byte_q, ctrl_auto_crc_tx_q,
                 ctrl_auto_anticoll_q, ctrl_enable_q};
      end
      StatusAddr: begin
        rdata[0]    = field_on_bus;
        rdata[3:1]  = effective_state_bus;
        rdata[4]    = rx_frame_ready_q;
        rdata[5]    = rx_crc_ok_bus_q;
        rdata[6]    = rx_parity_err_bus_q;
        rdata[7]    = rx_overrun_bus_q;
        rdata[8]    = effective_tx_busy_bus;
        rdata[9]    = tx_fifo_wready_bus;
        rdata[10]   = rx_sw_avail;
        rdata[11]   = (effective_state_bus == 3'd4);
      end
      AtqaAddr:      rdata = {16'd0, atqa_q};
      SakAddr:       rdata = {24'd0, sak_q};
      Uid0Addr:      rdata = uid0_q;
      Uid1Addr:      rdata = {8'd0, uid1_q};
      RxInfoAddr:    rdata = {8'd0, rx_last_bits_bus_q, rx_len_bus_q};
      RxDataAddr:    rdata = rx_sw_avail ? {1'b1, 23'd0, rx_rdata_byte} : 32'd0;
      FdtCyclesAddr: rdata = fdt_cycles_bus_q;
      default:       rdata = 32'd0;
    endcase
  end

  // TX FIFO write from bus
  logic tx_data_wr;
  assign tx_data_wr         = we && (addr == TxDataAddr) && be[0];
  assign tx_fifo_wvalid_bus = tx_data_wr && tx_fifo_wready_bus;
  assign tx_fifo_wdata_bus  = {tx_gen_bus_q, wdata[7:0]};

  // Sync TX done toggle from RF domain to bus domain
  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b0)
  ) u_tx_sw_done_sync (
    .clk_i (clk_i),
    .rst_ni(rst_ni),
    .d_i   (tx_sw_done_tog_rf_q),
    .q_o   (tx_sw_done_tog_bus)
  );
  assign tx_sw_done_pulse_bus = tx_sw_done_tog_bus ^ tx_sw_done_prev_q;

  // Bus-domain sequential registers & CDC source control
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      ctrl_enable_q        <= 1'b0;
      ctrl_auto_anticoll_q <= 1'b1;
      ctrl_auto_crc_tx_q   <= 1'b1;
      ctrl_uid_7byte_q     <= 1'b0;
      atqa_q               <= 16'h0004;
      sak_q                <= 8'h20;
      uid0_q               <= 32'h4443_4343;
      uid1_q               <= 24'h030201;
      go_halt_tog_bus_q    <= 1'b0;
      tx_gen_bus_q         <= 3'd0;
      tx_queued_len_q      <= 9'd0;
      tx_cmd_in_flight_q   <= 1'b0;
      tx_sw_done_prev_q    <= 1'b0;
      field_on_bus_prev_q  <= 1'b0;
      rx_frame_ready_q     <= 1'b0;
      rx_crc_ok_bus_q      <= 1'b0;
      rx_parity_err_bus_q  <= 1'b0;
      rx_overrun_bus_q     <= 1'b0;
      rx_len_bus_q         <= 16'd0;
      rx_last_bits_bus_q   <= 8'd0;
      rx_active_id_q       <= 4'd0;
      rx_flushing_q        <= 1'b0;
      rx_flush_id_q        <= 4'd0;
      state_bus_q          <= 3'd0;
      fdt_cycles_bus_q     <= 32'd0;
      cfg_dirty_q          <= 1'b0;
      cfg_req_q            <= 1'b0;
      cfg_snap_q           <= {24'h030201, 32'h4443_4343, 8'h20, 16'h0004, 1'b0, 1'b1, 1'b1, 1'b0};
      tx_cmd_req_q         <= 1'b0;
      tx_cmd_snap_q        <= '0;
    end else begin
      field_on_bus_prev_q <= field_on_bus;
      tx_sw_done_prev_q   <= tx_sw_done_tog_bus;

      // Writable config registers
      if (we) begin
        case (addr)
          CtrlAddr: begin
            if (be[0]) begin
              ctrl_enable_q        <= wdata[0];
              ctrl_auto_anticoll_q <= wdata[1];
              ctrl_auto_crc_tx_q   <= wdata[2];
              ctrl_uid_7byte_q     <= wdata[3];
            end
          end
          AtqaAddr: begin
            if (be[0]) atqa_q[7:0]  <= wdata[7:0];
            if (be[1]) atqa_q[15:8] <= wdata[15:8];
          end
          SakAddr: begin
            if (be[0]) sak_q <= wdata[7:0];
          end
          Uid0Addr: begin
            if (be[0]) uid0_q[7:0]   <= wdata[7:0];
            if (be[1]) uid0_q[15:8]  <= wdata[15:8];
            if (be[2]) uid0_q[23:16] <= wdata[23:16];
            if (be[3]) uid0_q[31:24] <= wdata[31:24];
          end
          Uid1Addr: begin
            if (be[0]) uid1_q[7:0]   <= wdata[7:0];
            if (be[1]) uid1_q[15:8]  <= wdata[15:8];
            if (be[2]) uid1_q[23:16] <= wdata[23:16];
          end
          default: ;
        endcase
      end

      // Config CDC launcher (stable snapshot while cfg_req_q is high)
      if (cfg_req_q) begin
        if (cfg_reg_wr) begin
          cfg_dirty_q <= 1'b1;
        end
        if (cfg_src_ack) begin
          cfg_req_q <= 1'b0;
        end
      end else if (cfg_dirty_q) begin
        cfg_snap_q  <= {uid1_q, uid0_q, sak_q, atqa_q,
                        ctrl_uid_7byte_q, ctrl_auto_crc_tx_q,
                        ctrl_auto_anticoll_q, ctrl_enable_q};
        cfg_req_q   <= 1'b1;
        cfg_dirty_q <= cfg_reg_wr;
      end else if (cfg_reg_wr) begin
        // Wait 1 cycle so updated *_q flops are captured cleanly into cfg_snap_q
        cfg_dirty_q <= 1'b1;
      end

      // GO_HALT W1P toggle
      if (ctrl_go_halt_wr) begin
        go_halt_tog_bus_q <= !go_halt_tog_bus_q;
      end

      // TX FIFO queued length & generation tracking
      if (ctrl_clear_tx_wr || field_fell_bus) begin
        tx_gen_bus_q    <= tx_gen_bus_q + 3'd1;
        tx_queued_len_q <= 9'd0;
      end else if (tx_cmd_start_wr) begin
        tx_queued_len_q <= 9'd0;
      end else if (tx_fifo_wvalid_bus && tx_queued_len_q < 9'd256) begin
        tx_queued_len_q <= tx_queued_len_q + 9'd1;
      end

      // TX_CMD CDC launcher & TX_BUSY tracking
      if (tx_cmd_req_q && tx_cmd_src_ack) begin
        tx_cmd_req_q <= 1'b0;
      end else if (tx_cmd_start_wr && !tx_cmd_req_q && field_on_bus && ctrl_enable_q) begin
        tx_cmd_snap_q <= {tx_gen_bus_q, tx_queued_len_q, wdata[1],
                          be[1] ? wdata[15:8] : 8'd0};
        tx_cmd_req_q  <= 1'b1;
      end

      if (field_fell_bus || !ctrl_enable_q) begin
        tx_cmd_in_flight_q <= 1'b0;
      end else if (tx_cmd_start_wr && !tx_cmd_req_q && field_on_bus && ctrl_enable_q) begin
        tx_cmd_in_flight_q <= 1'b1;
      end else if (tx_sw_done_pulse_bus) begin
        tx_cmd_in_flight_q <= 1'b0;
      end

      // RX flush drain completion
      if (rx_flushing_q && (!rx_fifo_rvalid_bus || (rx_rdata_tag != rx_flush_id_q))) begin
        rx_flushing_q <= 1'b0;
      end

      // RX frame status / CLEAR_RX / field-off / new frame arrival
      if (ctrl_clear_rx_wr || field_fell_bus) begin
        if (rx_frame_ready_q) begin
          rx_flushing_q <= 1'b1;
          rx_flush_id_q <= rx_active_id_q;
        end
        rx_frame_ready_q    <= 1'b0;
        rx_crc_ok_bus_q     <= 1'b0;
        rx_parity_err_bus_q <= 1'b0;
        rx_overrun_bus_q    <= 1'b0;
        rx_len_bus_q        <= 16'd0;
        rx_last_bits_bus_q  <= 8'd0;
      end else if (!field_on_bus) begin
        rx_frame_ready_q <= 1'b0;
        if (rx_meta_dst_ack) begin
          rx_flushing_q <= 1'b1;
          rx_flush_id_q <= rx_meta_dst_id;
        end
      end else if (tx_cmd_start_wr) begin
        if (rx_frame_ready_q) begin
          rx_flushing_q <= 1'b1;
          rx_flush_id_q <= rx_active_id_q;
        end
        rx_frame_ready_q <= 1'b0;
      end else if (rx_meta_dst_ack) begin
        rx_frame_ready_q    <= 1'b1;
        rx_active_id_q      <= rx_meta_dst_id;
        rx_len_bus_q        <= rx_meta_dst_len;
        rx_last_bits_bus_q  <= rx_meta_dst_last_bits;
        rx_crc_ok_bus_q     <= rx_meta_dst_crc_ok;
        rx_parity_err_bus_q <= rx_meta_dst_parity_err;
        rx_overrun_bus_q    <= rx_overrun_bus_q || rx_meta_dst_overrun;
      end

      // Synced Layer 3 state & FDT_CYCLES snapshots
      if (!field_on_bus) begin
        state_bus_q      <= 3'd0;
        fdt_cycles_bus_q <= 32'd0;
      end else begin
        if (state_dst_req) begin
          state_bus_q <= state_dst_data;
        end
        if (fdt_dst_req) begin
          fdt_cycles_bus_q <= fdt_dst_data;
        end
      end
    end
  end

  // ---------------------------------------------------------------------------
  // CDC primitives between clk_i and rf_clk_i
  // ---------------------------------------------------------------------------
  prim_sync_reqack_data #(
    .Width      (CfgWidth),
    .DataSrc2Dst(1'b1)
  ) u_cfg_cdc (
    .clk_src_i (clk_i),
    .rst_src_ni(rst_ni),
    .clk_dst_i (rf_clk_i),
    .rst_dst_ni(rf_rst_n),
    .req_chk_i (1'b1),
    .src_req_i (cfg_req_q),
    .src_ack_o (cfg_src_ack),
    .dst_req_o (cfg_dst_req),
    .dst_ack_i (cfg_dst_req),
    .data_i    (cfg_snap_q),
    .data_o    (cfg_dst_data)
  );

  prim_sync_reqack_data #(
    .Width      (TxCmdW),
    .DataSrc2Dst(1'b1)
  ) u_tx_cmd_cdc (
    .clk_src_i (clk_i),
    .rst_src_ni(rst_ni),
    .clk_dst_i (rf_clk_i),
    .rst_dst_ni(rf_rst_n),
    .req_chk_i (1'b1),
    .src_req_i (tx_cmd_req_q),
    .src_ack_o (tx_cmd_src_ack),
    .dst_req_o (tx_cmd_dst_req),
    .dst_ack_i (tx_cmd_dst_ack),
    .data_i    (tx_cmd_snap_q),
    .data_o    (tx_cmd_dst_data)
  );

  prim_sync_reqack_data #(
    .Width      (RxMetaW),
    .DataSrc2Dst(1'b1)
  ) u_rx_meta_cdc (
    .clk_src_i (rf_clk_i),
    .rst_src_ni(rf_rst_n),
    .clk_dst_i (clk_i),
    .rst_dst_ni(rst_ni),
    .req_chk_i (1'b1),
    .src_req_i (rx_meta_req_q),
    .src_ack_o (rx_meta_src_ack),
    .dst_req_o (rx_meta_dst_req),
    .dst_ack_i (rx_meta_dst_ack),
    .data_i    (rx_meta_snap_q),
    .data_o    (rx_meta_dst_data)
  );

  prim_sync_reqack_data #(
    .Width      (3),
    .DataSrc2Dst(1'b1)
  ) u_state_cdc (
    .clk_src_i (rf_clk_i),
    .rst_src_ni(rf_rst_n),
    .clk_dst_i (clk_i),
    .rst_dst_ni(rst_ni),
    .req_chk_i (1'b1),
    .src_req_i (state_req_q),
    .src_ack_o (state_src_ack),
    .dst_req_o (state_dst_req),
    .dst_ack_i (state_dst_req),
    .data_i    (state_sent_q),
    .data_o    (state_dst_data)
  );

  prim_sync_reqack_data #(
    .Width      (32),
    .DataSrc2Dst(1'b1)
  ) u_fdt_cdc (
    .clk_src_i (rf_clk_i),
    .rst_src_ni(rf_rst_n),
    .clk_dst_i (clk_i),
    .rst_dst_ni(rst_ni),
    .req_chk_i (1'b1),
    .src_req_i (fdt_req_q),
    .src_ack_o (fdt_src_ack),
    .dst_req_o (fdt_dst_req),
    .dst_ack_i (fdt_dst_req),
    .data_i    (fdt_snap_q),
    .data_o    (fdt_dst_data)
  );

  // Direct 2-flop syncs for single-bit / Gray signals
  logic go_halt_tog_rf, go_halt_prev_rf_q, go_halt_pulse_rf;
  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b0)
  ) u_go_halt_sync (
    .clk_i (rf_clk_i),
    .rst_ni(rf_rst_n),
    .d_i   (go_halt_tog_bus_q),
    .q_o   (go_halt_tog_rf)
  );
  assign go_halt_pulse_rf = go_halt_tog_rf ^ go_halt_prev_rf_q;

  logic [2:0] tx_gen_gray_bus_q, tx_gen_gray_rf, tx_gen_rf;
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) tx_gen_gray_bus_q <= 3'd0;
    else         tx_gen_gray_bus_q <= bin2gray3(tx_gen_bus_q);
  end
  prim_flop_2sync #(
    .Width(3),
    .ResetValue(3'd0)
  ) u_tx_gen_sync (
    .clk_i (rf_clk_i),
    .rst_ni(rf_rst_n),
    .d_i   (tx_gen_gray_bus_q),
    .q_o   (tx_gen_gray_rf)
  );
  assign tx_gen_rf = gray2bin3(tx_gen_gray_rf);

  // Async RX & TX FIFOs (depth 256)
  prim_fifo_async #(
    .Width(12),
    .Depth(FifoDepth)
  ) u_rx_fifo (
    .clk_wr_i (rf_clk_i),
    .rst_wr_ni(rf_rst_n),
    .wvalid_i (rx_fifo_wvalid_rf),
    .wready_o (rx_fifo_wready_rf),
    .wdata_i  (rx_fifo_wdata_rf),
    .wdepth_o (),
    .clk_rd_i (clk_i),
    .rst_rd_ni(rst_ni),
    .rvalid_o (rx_fifo_rvalid_bus),
    .rready_i (rx_fifo_rready_bus),
    .rdata_o  (rx_fifo_rdata_bus),
    .rdepth_o ()
  );

  prim_fifo_async #(
    .Width(11),
    .Depth(FifoDepth)
  ) u_tx_fifo (
    .clk_wr_i (clk_i),
    .rst_wr_ni(rst_ni),
    .wvalid_i (tx_fifo_wvalid_bus),
    .wready_o (tx_fifo_wready_bus),
    .wdata_i  (tx_fifo_wdata_bus),
    .wdepth_o (),
    .clk_rd_i (rf_clk_i),
    .rst_rd_ni(rf_rst_n),
    .rvalid_o (tx_fifo_rvalid_rf),
    .rready_i (tx_fifo_rready_rf),
    .rdata_o  (tx_fifo_rdata_rf),
    .rdepth_o ()
  );

  // ---------------------------------------------------------------------------
  // RF-domain shadow configuration, PHY, and Layer 3 anticollision FSM
  // ---------------------------------------------------------------------------
  logic        enable_rf_q;
  logic        auto_anticoll_rf_q;
  logic        auto_crc_tx_rf_q;
  logic        uid_7byte_rf_q;
  logic [15:0] atqa_rf_q;
  logic [7:0]  sak_rf_q;
  logic [31:0] uid0_rf_q;
  logic [23:0] uid1_rf_q;

  logic session_en_rf;
  assign session_en_rf = field_on_rf && enable_rf_q;

  // PHY <-> Anticoll / Wrapper wires
  logic        phy_rx_frame_start, phy_rx_byte_valid, phy_rx_frame_done, phy_rx_frame_abort;
  logic [7:0]  phy_rx_byte_data;
  logic        phy_rx_is_short;
  logic [6:0]  phy_rx_short_cmd;
  logic [15:0] phy_rx_byte_cnt;
  logic [7:0]  phy_rx_last_byte;
  logic [2:0]  phy_rx_last_bits;
  logic        phy_rx_crc_ok, phy_rx_parity_err;
  logic [31:0] phy_fdt_eof_cycles;
  logic        phy_tx_start, phy_tx_append_crc;
  logic [7:0]  phy_tx_fdt_min_n;
  logic [2:0]  phy_tx_start_bit;
  logic        phy_tx_byte_valid, phy_tx_byte_ready;
  logic [7:0]  phy_tx_byte_data;
  logic        phy_tx_busy, phy_tx_done;
  logic        phy_rf_tx;

  // Gate external rf_tx_o immediately when rf_field_i is low (even if rf_clk_i stops)
  assign rf_tx_o = rf_field_i && session_en_rf && phy_rf_tx;

  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b0)
  ) u_tx_busy_sync (
    .clk_i (clk_i),
    .rst_ni(rst_ni),
    .d_i   (phy_tx_busy),
    .q_o   (tx_busy_bus)
  );

  // HW Layer 3 TX channel
  logic       hw_tx_start, hw_tx_append_crc, hw_tx_active;
  logic [2:0] hw_tx_start_bit;
  logic       hw_tx_byte_valid, hw_tx_byte_ready, hw_tx_done;
  logic [7:0] hw_tx_byte_data;
  logic [2:0] state_rf;
  logic       l4_frame_done;
  logic       sw_halt_after_tx_rf;

  cccd_iso14443_phy u_phy (
    .clk_i           (rf_clk_i),
    .rst_ni          (rf_rst_n),
    .session_en_i    (session_en_rf),
    .rf_rx_i         (rf_rx_i),
    .rf_tx_o         (phy_rf_tx),
    .rx_frame_start_o(phy_rx_frame_start),
    .rx_byte_valid_o (phy_rx_byte_valid),
    .rx_byte_data_o  (phy_rx_byte_data),
    .rx_frame_done_o (phy_rx_frame_done),
    .rx_frame_abort_o(phy_rx_frame_abort),
    .rx_is_short_o   (phy_rx_is_short),
    .rx_short_cmd_o  (phy_rx_short_cmd),
    .rx_byte_cnt_o   (phy_rx_byte_cnt),
    .rx_last_byte_o  (phy_rx_last_byte),
    .rx_last_bits_o  (phy_rx_last_bits),
    .rx_crc_ok_o     (phy_rx_crc_ok),
    .rx_parity_err_o (phy_rx_parity_err),
    .fdt_eof_cycles_o(phy_fdt_eof_cycles),
    .tx_start_i      (phy_tx_start),
    .tx_fdt_min_n_i  (phy_tx_fdt_min_n),
    .tx_append_crc_i (phy_tx_append_crc),
    .tx_start_bit_i  (phy_tx_start_bit),
    .tx_byte_valid_i (phy_tx_byte_valid),
    .tx_byte_data_i  (phy_tx_byte_data),
    .tx_byte_ready_o (phy_tx_byte_ready),
    .tx_busy_o       (phy_tx_busy),
    .tx_done_o       (phy_tx_done)
  );

  cccd_iso14443_anticoll u_anticoll (
    .clk_i             (rf_clk_i),
    .rst_ni            (rf_rst_n),
    .rf_field_i        (field_on_rf),
    .enable_i          (enable_rf_q),
    .auto_anticoll_i   (auto_anticoll_rf_q),
    .uid_7byte_i       (uid_7byte_rf_q),
    .atqa_i            (atqa_rf_q),
    .sak_i             (sak_rf_q),
    .uid0_i            (uid0_rf_q),
    .uid1_i            (uid1_rf_q),
    .go_halt_i         (go_halt_pulse_rf),
    .halt_after_tx_i   (sw_halt_after_tx_rf),
    .rx_frame_start_i  (phy_rx_frame_start),
    .rx_byte_valid_i   (phy_rx_byte_valid),
    .rx_byte_data_i    (phy_rx_byte_data),
    .rx_frame_done_i   (phy_rx_frame_done),
    .rx_is_short_i     (phy_rx_is_short),
    .rx_short_cmd_i    (phy_rx_short_cmd),
    .rx_byte_cnt_i     (phy_rx_byte_cnt),
    .rx_last_byte_i    (phy_rx_last_byte),
    .rx_last_bits_i    (phy_rx_last_bits),
    .rx_crc_ok_i       (phy_rx_crc_ok),
    .rx_parity_err_i   (phy_rx_parity_err),
    .hw_tx_start_o     (hw_tx_start),
    .hw_tx_append_crc_o(hw_tx_append_crc),
    .hw_tx_start_bit_o (hw_tx_start_bit),
    .hw_tx_byte_valid_o(hw_tx_byte_valid),
    .hw_tx_byte_data_o (hw_tx_byte_data),
    .hw_tx_byte_ready_i(hw_tx_byte_ready),
    .hw_tx_done_i      (hw_tx_done),
    .hw_tx_active_o    (hw_tx_active),
    .state_o           (state_rf),
    .l4_frame_done_o   (l4_frame_done)
  );

  // ---------------------------------------------------------------------------
  // SW TX engine in rf_clk_i domain
  // ---------------------------------------------------------------------------
  typedef enum logic [1:0] {
    SwTxIdle  = 2'd0,
    SwTxDrain = 2'd1,
    SwTxRun   = 2'd2
  } sw_tx_state_e;

  sw_tx_state_e sw_tx_state_q;
  logic [2:0]   sw_tx_gen_q;
  logic [8:0]   sw_tx_rem_q;
  logic         sw_tx_halt_q;
  logic [7:0]   sw_tx_fdt_n_q;
  logic         sw_tx_start;
  logic         sw_tx_byte_valid, sw_tx_byte_ready, sw_tx_done;
  logic [7:0]   sw_tx_byte_data;

  logic [2:0] tx_fifo_rtag_rf;
  logic [7:0] tx_fifo_rbyte_rf;
  assign tx_fifo_rtag_rf  = tx_fifo_rdata_rf[10:8];
  assign tx_fifo_rbyte_rf = tx_fifo_rdata_rf[7:0];

  logic [2:0] cmd_tx_gen;
  logic [8:0] cmd_tx_len;
  logic       cmd_halt_after_tx;
  logic [7:0] cmd_fdt_min_n;
  assign {cmd_tx_gen, cmd_tx_len, cmd_halt_after_tx, cmd_fdt_min_n} = tx_cmd_dst_data;

  assign tx_cmd_dst_ack = tx_cmd_dst_req && (sw_tx_state_q == SwTxIdle) &&
                          (!session_en_rf || (!hw_tx_active && !phy_tx_busy));

  assign sw_tx_start = (sw_tx_state_q == SwTxDrain) && session_en_rf &&
                       (sw_tx_rem_q != 9'd0) && tx_fifo_rvalid_rf &&
                       (tx_fifo_rtag_rf == sw_tx_gen_q);

  assign sw_tx_byte_valid = (sw_tx_state_q == SwTxRun) && (sw_tx_rem_q != 9'd0) &&
                            tx_fifo_rvalid_rf && (tx_fifo_rtag_rf == sw_tx_gen_q);
  assign sw_tx_byte_data  = tx_fifo_rbyte_rf;

  // Multiplex HW Layer 3 TX and SW Layer 4 TX onto PHY TX port
  assign phy_tx_start      = hw_tx_start || sw_tx_start;
  assign phy_tx_fdt_min_n  = hw_tx_active ? 8'd9 : sw_tx_fdt_n_q;
  assign phy_tx_append_crc = hw_tx_active ? hw_tx_append_crc : auto_crc_tx_rf_q;
  assign phy_tx_start_bit  = hw_tx_active ? hw_tx_start_bit : 3'd0;
  assign phy_tx_byte_valid = hw_tx_active ? hw_tx_byte_valid : sw_tx_byte_valid;
  assign phy_tx_byte_data  = hw_tx_active ? hw_tx_byte_data : sw_tx_byte_data;

  assign hw_tx_byte_ready = hw_tx_active && phy_tx_byte_ready;
  assign hw_tx_done       = hw_tx_active && phy_tx_done;
  assign sw_tx_byte_ready = !hw_tx_active && (sw_tx_state_q == SwTxRun) && phy_tx_byte_ready;
  assign sw_tx_done       = !hw_tx_active && (sw_tx_state_q == SwTxRun) && phy_tx_done;

  assign sw_halt_after_tx_rf = (sw_tx_done && sw_tx_halt_q) ||
                               ((sw_tx_state_q == SwTxDrain) && session_en_rf &&
                                (sw_tx_rem_q == 9'd0) && sw_tx_halt_q);

  // Drain stale TX FIFO bytes whenever idle or before starting SW TX
  logic tx_idle_stale_pop, tx_drain_stale_pop;
  assign tx_idle_stale_pop  = (sw_tx_state_q == SwTxIdle) && tx_fifo_rvalid_rf &&
                              (tx_fifo_rtag_rf != tx_gen_rf);
  assign tx_drain_stale_pop = (sw_tx_state_q == SwTxDrain) && (sw_tx_rem_q != 9'd0) &&
                              tx_fifo_rvalid_rf && (tx_fifo_rtag_rf != sw_tx_gen_q);
  assign tx_fifo_rready_rf  = tx_idle_stale_pop || tx_drain_stale_pop ||
                              (sw_tx_byte_ready && sw_tx_byte_valid);

  // ---------------------------------------------------------------------------
  // RX Layer 4 2-byte CRC-strip pipeline & metadata CDC in rf_clk_i domain
  // ---------------------------------------------------------------------------
  typedef enum logic [1:0] {
    RxFwdIdle = 2'd0,
    RxFwdPush = 2'd1,
    RxFwdWait = 2'd2
  } rx_fwd_state_e;

  rx_fwd_state_e rx_fwd_state_q;
  logic [3:0]    rx_frame_id_q;
  logic [7:0]    pipe_d0_q, pipe_d1_q;
  logic [1:0]    pipe_cnt_q;
  logic          rx_overrun_rf_q;
  logic [7:0]    final_buf_q [3];
  logic [1:0]    final_cnt_q, final_idx_q;
  logic [1:0]    rx_wait_cnt_q;
  logic [3:0]    meta_id_q;
  logic [15:0]   meta_len_q;
  logic [7:0]    meta_last_bits_q;
  logic          meta_crc_ok_q, meta_parity_err_q;

  logic rx_fwd_en;
  assign rx_fwd_en = session_en_rf && (!auto_anticoll_rf_q || (state_rf == 3'd4));

  logic rx_stream_push, rx_final_push;
  assign rx_stream_push = (rx_fwd_state_q == RxFwdIdle) && rx_fwd_en &&
                          phy_rx_byte_valid && (pipe_cnt_q == 2'd2);
  assign rx_final_push  = (rx_fwd_state_q == RxFwdPush) && (final_idx_q < final_cnt_q);

  assign rx_fifo_wvalid_rf = rx_stream_push || rx_final_push;
  assign rx_fifo_wdata_rf  = rx_final_push ? {meta_id_q, final_buf_q[final_idx_q]}
                                           : {rx_frame_id_q, pipe_d0_q};

  logic unused_rx_abort;
  assign unused_rx_abort = phy_rx_frame_abort;

  always_ff @(posedge rf_clk_i or negedge rf_rst_n) begin
    if (!rf_rst_n) begin
      enable_rf_q         <= 1'b0;
      auto_anticoll_rf_q  <= 1'b1;
      auto_crc_tx_rf_q    <= 1'b1;
      uid_7byte_rf_q      <= 1'b0;
      atqa_rf_q           <= 16'h0004;
      sak_rf_q            <= 8'h20;
      uid0_rf_q           <= 32'h4443_4343;
      uid1_rf_q           <= 24'h030201;
      go_halt_prev_rf_q   <= 1'b0;
      sw_tx_state_q       <= SwTxIdle;
      sw_tx_gen_q         <= 3'd0;
      sw_tx_rem_q         <= 9'd0;
      sw_tx_halt_q        <= 1'b0;
      sw_tx_fdt_n_q       <= 8'd9;
      tx_sw_done_tog_rf_q <= 1'b0;
      rx_fwd_state_q      <= RxFwdIdle;
      rx_frame_id_q       <= 4'd0;
      pipe_d0_q           <= 8'h00;
      pipe_d1_q           <= 8'h00;
      pipe_cnt_q          <= 2'd0;
      rx_overrun_rf_q     <= 1'b0;
      for (int i = 0; i < 3; i++) final_buf_q[i] <= 8'h00;
      final_cnt_q         <= 2'd0;
      final_idx_q         <= 2'd0;
      rx_wait_cnt_q       <= 2'd0;
      meta_id_q           <= 4'd0;
      meta_len_q          <= 16'd0;
      meta_last_bits_q    <= 8'd0;
      meta_crc_ok_q       <= 1'b0;
      meta_parity_err_q   <= 1'b0;
      rx_meta_req_q       <= 1'b0;
      rx_meta_snap_q      <= '0;
      state_req_q         <= 1'b0;
      state_sent_q        <= 3'd0;
      fdt_req_q           <= 1'b0;
      fdt_snap_q          <= 32'd0;
    end else begin
      go_halt_prev_rf_q <= go_halt_tog_rf;

      // Latch atomic config updates from bus domain
      if (cfg_dst_req) begin
        {uid1_rf_q, uid0_rf_q, sak_rf_q, atqa_rf_q,
         uid_7byte_rf_q, auto_crc_tx_rf_q, auto_anticoll_rf_q, enable_rf_q} <= cfg_dst_data;
      end

      // State CDC reporter (rf_clk_i -> clk_i)
      if (state_req_q) begin
        if (state_src_ack) state_req_q <= 1'b0;
      end else if (state_rf != state_sent_q) begin
        state_sent_q <= state_rf;
        state_req_q  <= 1'b1;
      end

      // FDT_CYCLES CDC reporter (rf_clk_i -> clk_i)
      if (fdt_req_q) begin
        if (fdt_src_ack) fdt_req_q <= 1'b0;
      end else if (session_en_rf && (phy_fdt_eof_cycles != fdt_snap_q)) begin
        fdt_snap_q <= phy_fdt_eof_cycles;
        fdt_req_q  <= 1'b1;
      end

      // RX metadata CDC completion
      if (rx_meta_req_q && rx_meta_src_ack) begin
        rx_meta_req_q <= 1'b0;
      end

      // SW TX FSM
      case (sw_tx_state_q)
        SwTxIdle: begin
          if (tx_cmd_dst_ack) begin
            if (!session_en_rf) begin
              tx_sw_done_tog_rf_q <= !tx_sw_done_tog_rf_q;
            end else begin
              sw_tx_gen_q   <= cmd_tx_gen;
              sw_tx_rem_q   <= cmd_tx_len;
              sw_tx_halt_q  <= cmd_halt_after_tx;
              sw_tx_fdt_n_q <= cmd_fdt_min_n;
              sw_tx_state_q <= SwTxDrain;
            end
          end
        end

        SwTxDrain: begin
          if (!session_en_rf || (sw_tx_rem_q == 9'd0)) begin
            tx_sw_done_tog_rf_q <= !tx_sw_done_tog_rf_q;
            sw_tx_state_q       <= SwTxIdle;
          end else if (sw_tx_start) begin
            sw_tx_state_q <= SwTxRun;
          end
        end

        SwTxRun: begin
          if (sw_tx_byte_ready && sw_tx_byte_valid) begin
            sw_tx_rem_q <= sw_tx_rem_q - 9'd1;
          end
          if (sw_tx_done || !session_en_rf) begin
            tx_sw_done_tog_rf_q <= !tx_sw_done_tog_rf_q;
            sw_tx_state_q       <= SwTxIdle;
          end
        end

        default: sw_tx_state_q <= SwTxIdle;
      endcase

      // RX Layer 4 2-byte CRC-strip delay pipeline & frame commit FSM
      if (!session_en_rf) begin
        rx_fwd_state_q  <= RxFwdIdle;
        pipe_cnt_q      <= 2'd0;
        rx_overrun_rf_q <= 1'b0;
      end else begin
        case (rx_fwd_state_q)
          RxFwdIdle: begin
            if (phy_rx_frame_start) begin
              rx_frame_id_q   <= rx_frame_id_q + 4'd1;
              pipe_cnt_q      <= 2'd0;
              rx_overrun_rf_q <= 1'b0;
            end else if (rx_fwd_en && phy_rx_byte_valid) begin
              if (pipe_cnt_q == 2'd0) begin
                pipe_d0_q  <= phy_rx_byte_data;
                pipe_cnt_q <= 2'd1;
              end else if (pipe_cnt_q == 2'd1) begin
                pipe_d1_q  <= phy_rx_byte_data;
                pipe_cnt_q <= 2'd2;
              end else begin
                if (!rx_fifo_wready_rf) rx_overrun_rf_q <= 1'b1;
                pipe_d0_q <= pipe_d1_q;
                pipe_d1_q <= phy_rx_byte_data;
              end
            end

            if (l4_frame_done) begin
              meta_id_q         <= rx_frame_id_q;
              meta_parity_err_q <= phy_rx_parity_err;
              final_idx_q       <= 2'd0;
              if (phy_rx_is_short) begin
                final_buf_q[0]   <= {1'b0, phy_rx_short_cmd};
                final_cnt_q      <= 2'd1;
                meta_len_q       <= 16'd1;
                meta_last_bits_q <= 8'd7;
                meta_crc_ok_q    <= 1'b0;
              end else if (phy_rx_last_bits == 3'd0 && phy_rx_byte_cnt >= 16'd2) begin
                // Strip 2-byte CRC_A held in (pipe_d0_q, pipe_d1_q)
                final_cnt_q      <= 2'd0;
                meta_len_q       <= phy_rx_byte_cnt - 16'd2;
                meta_last_bits_q <= 8'd0;
                meta_crc_ok_q    <= phy_rx_crc_ok;
              end else if (phy_rx_last_bits == 3'd0 && phy_rx_byte_cnt == 16'd1) begin
                final_buf_q[0]   <= pipe_d0_q;
                final_cnt_q      <= 2'd1;
                meta_len_q       <= 16'd1;
                meta_last_bits_q <= 8'd0;
                meta_crc_ok_q    <= 1'b0;
              end else begin
                // Partial last byte (raw / non-auto-anticoll mode)
                if (pipe_cnt_q == 2'd0) begin
                  final_buf_q[0] <= phy_rx_last_byte;
                  final_cnt_q    <= 2'd1;
                end else if (pipe_cnt_q == 2'd1) begin
                  final_buf_q[0] <= pipe_d0_q;
                  final_buf_q[1] <= phy_rx_last_byte;
                  final_cnt_q    <= 2'd2;
                end else begin
                  final_buf_q[0] <= pipe_d0_q;
                  final_buf_q[1] <= pipe_d1_q;
                  final_buf_q[2] <= phy_rx_last_byte;
                  final_cnt_q    <= 2'd3;
                end
                meta_len_q       <= phy_rx_byte_cnt + 16'd1;
                meta_last_bits_q <= {5'd0, phy_rx_last_bits};
                meta_crc_ok_q    <= 1'b0;
              end
              rx_fwd_state_q <= RxFwdPush;
            end
          end

          RxFwdPush: begin
            if (final_idx_q < final_cnt_q) begin
              if (!rx_fifo_wready_rf) rx_overrun_rf_q <= 1'b1;
              final_idx_q <= final_idx_q + 2'd1;
            end else begin
              rx_wait_cnt_q  <= 2'd2;
              rx_fwd_state_q <= RxFwdWait;
            end
          end

          RxFwdWait: begin
            if (rx_wait_cnt_q != 2'd0) begin
              rx_wait_cnt_q <= rx_wait_cnt_q - 2'd1;
            end else if (!rx_meta_req_q) begin
              rx_meta_snap_q <= {meta_id_q, rx_overrun_rf_q, meta_parity_err_q,
                                 meta_crc_ok_q, meta_last_bits_q, meta_len_q};
              rx_meta_req_q  <= 1'b1;
              rx_fwd_state_q <= RxFwdIdle;
            end
          end

          default: rx_fwd_state_q <= RxFwdIdle;
        endcase
      end
    end
  end

endmodule
