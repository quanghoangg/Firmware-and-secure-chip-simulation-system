// ISO/IEC 14443-2 Type A physical layer (106 kbps, fc = 13.56 MHz, 1 ETU = 128 fc).
// - RX: 100% ASK Modified Miller decoder with short (7-bit), standard (8-bit + odd parity + CRC_A),
//       and bit-oriented anticollision (partial last byte) frame support.
// - TX: 847.5 kHz subcarrier (fc / 16) Manchester encoder with odd parity, optional CRC_A,
//       arbitrary start-bit offset for partial-NVB anticollision, and exact ISO 14443-3 FDT grid.
module cccd_iso14443_phy (
  input  logic        clk_i,
  input  logic        rst_ni,
  input  logic        session_en_i,
  input  logic        rf_rx_i,
  output logic        rf_tx_o,

  // RX frame/byte outputs (clk_i domain)
  output logic        rx_frame_start_o,
  output logic        rx_byte_valid_o,
  output logic [7:0]  rx_byte_data_o,
  output logic        rx_frame_done_o,
  output logic        rx_frame_abort_o,
  output logic        rx_is_short_o,
  output logic [6:0]  rx_short_cmd_o,
  output logic [15:0] rx_byte_cnt_o,
  output logic [7:0]  rx_last_byte_o,
  output logic [2:0]  rx_last_bits_o,
  output logic        rx_crc_ok_o,
  output logic        rx_parity_err_o,
  output logic [31:0] fdt_eof_cycles_o,

  // TX frame/byte inputs (clk_i domain)
  input  logic        tx_start_i,
  input  logic [7:0]  tx_fdt_min_n_i,
  input  logic        tx_append_crc_i,
  input  logic [2:0]  tx_start_bit_i,
  input  logic        tx_byte_valid_i,
  input  logic [7:0]  tx_byte_data_i,
  output logic        tx_byte_ready_o,
  output logic        tx_busy_o,
  output logic        tx_done_o
);

  // ISO/IEC 13239 CRC_A: init 0x6363, reflected poly 0x8408, no final inversion.
  function automatic logic [15:0] crc_a_byte(input logic [15:0] crc_in, input logic [7:0] data);
    logic [15:0] c;
    c = crc_in ^ {8'h00, data};
    for (int i = 0; i < 8; i++) begin
      if (c[0]) begin
        c = {1'b0, c[15:1]} ^ 16'h8408;
      end else begin
        c = {1'b0, c[15:1]};
      end
    end
    return c;
  endfunction

  // Odd parity bit for an 8-bit byte: total 1s across 9 bits is odd.
  function automatic logic odd_parity(input logic [7:0] data);
    return ~(^data);
  endfunction

  // ---------------------------------------------------------------------------
  // RX input synchronizer and edge / pause-width detector
  // ---------------------------------------------------------------------------
  logic rx_sync, rx_prev_q;
  logic rx_fall, rx_rise;

  prim_flop_2sync #(
    .Width(1),
    .ResetValue(1'b1)
  ) u_rx_sync (
    .clk_i,
    .rst_ni,
    .d_i(rf_rx_i),
    .q_o(rx_sync)
  );

  assign rx_fall = rx_prev_q && !rx_sync;
  assign rx_rise = !rx_prev_q && rx_sync;

  logic       pause_active_q;
  logic [6:0] pause_cnt_q;

  // ---------------------------------------------------------------------------
  // Exact ISO 14443-3 FDT timer (measured from rising edge of last PCD pause)
  // ---------------------------------------------------------------------------
  // Account for 2-flop synchronizer + 1-cycle edge detect latency so that
  // fdt_cnt_q == N on the exact N-th rf_clk_i cycle after rf_rx_i rises 0->1.
  logic [31:0] fdt_cnt_q;
  logic [6:0]  fdt_phase_q;
  logic        last_rx_bit_q;
  logic [31:0] fdt_eof_cnt_q;

  assign fdt_eof_cycles_o = fdt_eof_cnt_q;

  // ---------------------------------------------------------------------------
  // RX Modified Miller decoder state
  // ---------------------------------------------------------------------------
  typedef enum logic [1:0] {
    RX_IDLE = 2'd0,
    RX_SOF  = 2'd1,
    RX_DATA = 2'd2
  } rx_state_e;

  rx_state_e   rx_state_q;
  logic [6:0]  etu_cnt_q;
  logic        saw_z_q, saw_x_q;
  logic        prev_was_one_q;
  logic        pend_valid_q, pend_bit_q;
  logic        last_committed_bit_q;
  logic [3:0]  bit_pos_q;
  logic [7:0]  cur_byte_q;
  logic [15:0] byte_cnt_q;
  logic [15:0] rx_crc_q;
  logic        parity_err_q;

  // ---------------------------------------------------------------------------
  // TX Manchester + 847.5 kHz subcarrier encoder state
  // ---------------------------------------------------------------------------
  typedef enum logic [2:0] {
    TX_IDLE     = 3'd0,
    TX_WAIT_FDT = 3'd1,
    TX_SOF      = 3'd2,
    TX_DATA     = 3'd3,
    TX_EOF      = 3'd4
  } tx_state_e;

  tx_state_e   tx_state_q;
  logic [7:0]  tx_min_n_q;
  logic        tx_append_crc_q;
  logic [2:0]  tx_start_bit_q;
  logic [1:0]  tx_crc_stage_q;
  logic        tx_have_byte_q;
  logic [8:0]  tx_shift_q;
  logic [3:0]  tx_bit_idx_q;
  logic [6:0]  tx_tick_q;
  logic [15:0] tx_crc_q;

  assign tx_busy_o = (tx_state_q != TX_IDLE);

  logic [6:0]  fdt_offset;
  logic [31:0] fdt_min_target;
  logic [32:0] fdt_next;
  logic [6:0]  fdt_phase_next;
  logic        fdt_hit;

  assign fdt_offset     = last_rx_bit_q ? 7'd84 : 7'd20;
  assign fdt_min_target = {17'd0, tx_min_n_q, 7'd0} + {25'd0, fdt_offset};
  assign fdt_next       = {1'b0, fdt_cnt_q} + 33'd1;
  assign fdt_phase_next = fdt_phase_q + 7'd1;
  assign fdt_hit        = (fdt_next >= {1'b0, fdt_min_target}) && (fdt_phase_next == fdt_offset);

  assign tx_byte_ready_o = session_en_i && tx_byte_valid_i && (
    (tx_state_q == TX_WAIT_FDT && !tx_have_byte_q) ||
    (tx_state_q == TX_DATA && tx_tick_q == 7'd127 && tx_bit_idx_q == 4'd8 &&
     tx_crc_stage_q == 2'd0)
  );

  logic cur_tx_bit;
  assign cur_tx_bit = (tx_bit_idx_q <= 4'd8) ? tx_shift_q[tx_bit_idx_q] : 1'b0;

  logic tx_sub_en;
  always_comb begin
    tx_sub_en = 1'b0;
    if (session_en_i) begin
      case (tx_state_q)
        TX_SOF:  tx_sub_en = !tx_tick_q[6];
        TX_DATA: tx_sub_en = cur_tx_bit ? !tx_tick_q[6] : tx_tick_q[6];
        default: tx_sub_en = 1'b0;
      endcase
    end
  end

  // 847.5 kHz = fc / 16: cycles 0..7 HIGH, cycles 8..15 LOW.
  assign rf_tx_o = tx_sub_en && !tx_tick_q[3];

  // ---------------------------------------------------------------------------
  // RX + FDT sequential logic
  // ---------------------------------------------------------------------------
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      rx_prev_q            <= 1'b1;
      pause_active_q       <= 1'b0;
      pause_cnt_q          <= 7'd0;
      fdt_cnt_q            <= 32'd0;
      fdt_phase_q          <= 7'd0;
      last_rx_bit_q        <= 1'b0;
      fdt_eof_cnt_q        <= 32'd0;
      rx_state_q           <= RX_IDLE;
      etu_cnt_q            <= 7'd0;
      saw_z_q              <= 1'b0;
      saw_x_q              <= 1'b0;
      prev_was_one_q       <= 1'b0;
      pend_valid_q         <= 1'b0;
      pend_bit_q           <= 1'b0;
      last_committed_bit_q <= 1'b0;
      bit_pos_q            <= 4'd0;
      cur_byte_q           <= 8'h00;
      byte_cnt_q           <= 16'd0;
      rx_crc_q             <= 16'h6363;
      parity_err_q         <= 1'b0;
      rx_frame_start_o     <= 1'b0;
      rx_byte_valid_o      <= 1'b0;
      rx_byte_data_o       <= 8'h00;
      rx_frame_done_o      <= 1'b0;
      rx_frame_abort_o     <= 1'b0;
      rx_is_short_o        <= 1'b0;
      rx_short_cmd_o       <= 7'd0;
      rx_byte_cnt_o        <= 16'd0;
      rx_last_byte_o       <= 8'h00;
      rx_last_bits_o       <= 3'd0;
      rx_crc_ok_o          <= 1'b0;
      rx_parity_err_o      <= 1'b0;
    end else begin
      rx_prev_q        <= rx_sync;
      rx_frame_start_o <= 1'b0;
      rx_byte_valid_o  <= 1'b0;
      rx_frame_done_o  <= 1'b0;
      rx_frame_abort_o <= 1'b0;

      if (!session_en_i) begin
        pause_active_q       <= 1'b0;
        pause_cnt_q          <= 7'd0;
        fdt_cnt_q            <= 32'd0;
        fdt_phase_q          <= 7'd0;
        last_rx_bit_q        <= 1'b0;
        fdt_eof_cnt_q        <= 32'd0;
        rx_state_q           <= RX_IDLE;
        etu_cnt_q            <= 7'd0;
        saw_z_q              <= 1'b0;
        saw_x_q              <= 1'b0;
        prev_was_one_q       <= 1'b0;
        pend_valid_q         <= 1'b0;
        pend_bit_q           <= 1'b0;
        last_committed_bit_q <= 1'b0;
        bit_pos_q            <= 4'd0;
        cur_byte_q           <= 8'h00;
        byte_cnt_q           <= 16'd0;
        rx_crc_q             <= 16'h6363;
        parity_err_q         <= 1'b0;
      end else begin
        // Track pause duration
        if (rx_fall) begin
          pause_active_q <= 1'b1;
          pause_cnt_q    <= 7'd1;
        end else if (rx_rise) begin
          pause_active_q <= 1'b0;
        end else if (pause_active_q && !rx_sync && pause_cnt_q != 7'd127) begin
          pause_cnt_q <= pause_cnt_q + 7'd1;
        end

        // Exact FDT timer from rising edge of last pause during RX
        if ((rx_state_q == RX_SOF || rx_state_q == RX_DATA) && rx_rise) begin
          fdt_cnt_q   <= 32'd3;
          fdt_phase_q <= 7'd3;
        end else begin
          if (fdt_cnt_q != 32'hFFFF_FFFF) begin
            fdt_cnt_q <= fdt_cnt_q + 32'd1;
          end
          fdt_phase_q <= fdt_phase_q + 7'd1;
        end

        // Saturating counter since last RX EOF (overridden to 0 on EOF below)
        if (fdt_eof_cnt_q != 32'hFFFF_FFFF) begin
          fdt_eof_cnt_q <= fdt_eof_cnt_q + 32'd1;
        end

        // RX Modified Miller FSM
        case (rx_state_q)
          RX_IDLE: begin
            if (!tx_busy_o && !tx_start_i && rx_fall) begin
              rx_state_q <= RX_SOF;
              etu_cnt_q  <= 7'd0;
              saw_z_q    <= 1'b1;
              saw_x_q    <= 1'b0;
            end
          end

          RX_SOF: begin
            if ((rx_rise && pause_cnt_q < 7'd8) ||
                (pause_active_q && !rx_sync && pause_cnt_q >= 7'd64)) begin
              // Glitch or carrier loss during SOF
              rx_state_q <= RX_IDLE;
            end else if (rx_fall && etu_cnt_q >= 7'd32 && etu_cnt_q < 7'd96) begin
              // Unexpected X pause inside SOF
              rx_state_q <= RX_IDLE;
            end else if (etu_cnt_q == 7'd96) begin
              if (pause_active_q) begin
                rx_state_q <= RX_IDLE;
              end else begin
                rx_state_q           <= RX_DATA;
                rx_frame_start_o     <= 1'b1;
                prev_was_one_q       <= 1'b0;
                pend_valid_q         <= 1'b0;
                pend_bit_q           <= 1'b0;
                last_committed_bit_q <= 1'b0;
                bit_pos_q            <= 4'd0;
                cur_byte_q           <= 8'h00;
                byte_cnt_q           <= 16'd0;
                rx_crc_q             <= 16'h6363;
                parity_err_q         <= 1'b0;
                saw_x_q              <= 1'b0;
                if (rx_fall) begin
                  saw_z_q   <= 1'b1;
                  etu_cnt_q <= 7'd0;
                end else begin
                  saw_z_q   <= 1'b0;
                  etu_cnt_q <= 7'd97;
                end
              end
            end else begin
              etu_cnt_q <= etu_cnt_q + 7'd1;
            end
          end

          RX_DATA: begin
            if (pause_active_q && !rx_sync && pause_cnt_q >= 7'd64) begin
              // Carrier drop / stuck low
              rx_state_q       <= RX_IDLE;
              rx_frame_abort_o <= 1'b1;
            end else if (etu_cnt_q == 7'd96) begin
              // Evaluate completed ETU
              saw_x_q <= 1'b0;
              if (rx_fall) begin
                saw_z_q   <= 1'b1;
                etu_cnt_q <= 7'd0;
              end else begin
                saw_z_q   <= 1'b0;
                etu_cnt_q <= 7'd97;
              end

              case ({saw_z_q, saw_x_q})
                2'b01: begin
                  // Sequence X -> Logic '1'
                  if (pend_valid_q) begin
                    last_committed_bit_q <= pend_bit_q;
                    if (bit_pos_q < 4'd8) begin
                      cur_byte_q[bit_pos_q[2:0]] <= pend_bit_q;
                      bit_pos_q                  <= bit_pos_q + 4'd1;
                    end else begin
                      if (pend_bit_q != odd_parity(cur_byte_q)) begin
                        parity_err_q <= 1'b1;
                      end
                      rx_byte_valid_o <= 1'b1;
                      rx_byte_data_o  <= cur_byte_q;
                      rx_crc_q        <= crc_a_byte(rx_crc_q, cur_byte_q);
                      byte_cnt_q      <= byte_cnt_q + 16'd1;
                      bit_pos_q       <= 4'd0;
                      cur_byte_q      <= 8'h00;
                    end
                  end
                  pend_valid_q   <= 1'b1;
                  pend_bit_q     <= 1'b1;
                  prev_was_one_q <= 1'b1;
                end

                2'b10: begin
                  // Sequence Z -> Logic '0' (valid only after '0' or SOF)
                  if (prev_was_one_q) begin
                    rx_state_q       <= RX_IDLE;
                    rx_frame_abort_o <= 1'b1;
                  end else begin
                    if (pend_valid_q) begin
                      last_committed_bit_q <= pend_bit_q;
                      if (bit_pos_q < 4'd8) begin
                        cur_byte_q[bit_pos_q[2:0]] <= pend_bit_q;
                        bit_pos_q                  <= bit_pos_q + 4'd1;
                      end else begin
                        if (pend_bit_q != odd_parity(cur_byte_q)) begin
                          parity_err_q <= 1'b1;
                        end
                        rx_byte_valid_o <= 1'b1;
                        rx_byte_data_o  <= cur_byte_q;
                        rx_crc_q        <= crc_a_byte(rx_crc_q, cur_byte_q);
                        byte_cnt_q      <= byte_cnt_q + 16'd1;
                        bit_pos_q       <= 4'd0;
                        cur_byte_q      <= 8'h00;
                      end
                    end
                    pend_valid_q   <= 1'b1;
                    pend_bit_q     <= 1'b0;
                    prev_was_one_q <= 1'b0;
                  end
                end

                2'b00: begin
                  // Sequence Y
                  if (prev_was_one_q) begin
                    // Logic '0' after '1'
                    if (pend_valid_q) begin
                      last_committed_bit_q <= pend_bit_q;
                      if (bit_pos_q < 4'd8) begin
                        cur_byte_q[bit_pos_q[2:0]] <= pend_bit_q;
                        bit_pos_q                  <= bit_pos_q + 4'd1;
                      end else begin
                        if (pend_bit_q != odd_parity(cur_byte_q)) begin
                          parity_err_q <= 1'b1;
                        end
                        rx_byte_valid_o <= 1'b1;
                        rx_byte_data_o  <= cur_byte_q;
                        rx_crc_q        <= crc_a_byte(rx_crc_q, cur_byte_q);
                        byte_cnt_q      <= byte_cnt_q + 16'd1;
                        bit_pos_q       <= 4'd0;
                        cur_byte_q      <= 8'h00;
                      end
                    end
                    pend_valid_q   <= 1'b1;
                    pend_bit_q     <= 1'b0;
                    prev_was_one_q <= 1'b0;
                  end else begin
                    // Y after '0' -> EOF! Discard pend_bit_q (EOF's mandatory logic '0').
                    rx_state_q <= RX_IDLE;
                    if (pend_valid_q && (byte_cnt_q != 16'd0 || bit_pos_q != 4'd0)) begin
                      rx_frame_done_o <= 1'b1;
                      last_rx_bit_q   <= last_committed_bit_q;
                      rx_is_short_o   <= (byte_cnt_q == 16'd0) && (bit_pos_q == 4'd7);
                      rx_short_cmd_o  <= cur_byte_q[6:0];
                      rx_byte_cnt_o   <= byte_cnt_q;
                      rx_last_byte_o  <= cur_byte_q;
                      rx_last_bits_o  <= (bit_pos_q == 4'd8) ? 3'd0 : bit_pos_q[2:0];
                      rx_parity_err_o <= parity_err_q || (bit_pos_q == 4'd8);
                      rx_crc_ok_o     <= (byte_cnt_q >= 16'd2) && (bit_pos_q == 4'd0) &&
                                         (rx_crc_q == 16'h0000);
                      fdt_eof_cnt_q   <= 32'd0;
                    end else begin
                      rx_frame_abort_o <= 1'b1;
                    end
                  end
                end

                default: begin
                  // 2'b11: two pauses inside one ETU -> framing error
                  rx_state_q       <= RX_IDLE;
                  rx_frame_abort_o <= 1'b1;
                end
              endcase
            end else begin
              // Mid-ETU tracking and falling-edge re-synchronization
              if (rx_fall) begin
                if (etu_cnt_q >= 7'd97 || etu_cnt_q < 7'd32) begin
                  saw_z_q   <= 1'b1;
                  etu_cnt_q <= 7'd0;
                end else begin
                  saw_x_q   <= 1'b1;
                  etu_cnt_q <= 7'd64;
                end
              end else begin
                etu_cnt_q <= etu_cnt_q + 7'd1;
              end
            end
          end

          default: rx_state_q <= RX_IDLE;
        endcase
      end
    end
  end

  // ---------------------------------------------------------------------------
  // TX sequential logic
  // ---------------------------------------------------------------------------
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      tx_state_q      <= TX_IDLE;
      tx_min_n_q      <= 8'd9;
      tx_append_crc_q <= 1'b0;
      tx_start_bit_q  <= 3'd0;
      tx_crc_stage_q  <= 2'd0;
      tx_have_byte_q  <= 1'b0;
      tx_shift_q      <= 9'd0;
      tx_bit_idx_q    <= 4'd0;
      tx_tick_q       <= 7'd0;
      tx_crc_q        <= 16'h6363;
      tx_done_o       <= 1'b0;
    end else begin
      tx_done_o <= 1'b0;
      if (!session_en_i) begin
        tx_state_q     <= TX_IDLE;
        tx_have_byte_q <= 1'b0;
        tx_tick_q      <= 7'd0;
        tx_crc_stage_q <= 2'd0;
      end else begin
        case (tx_state_q)
          TX_IDLE: begin
            if (tx_start_i) begin
              tx_state_q      <= TX_WAIT_FDT;
              tx_min_n_q      <= (tx_fdt_min_n_i < 8'd9) ? 8'd9 : tx_fdt_min_n_i;
              tx_append_crc_q <= tx_append_crc_i;
              tx_start_bit_q  <= tx_start_bit_i;
              tx_crc_stage_q  <= 2'd0;
              tx_have_byte_q  <= 1'b0;
              tx_crc_q        <= 16'h6363;
              tx_tick_q       <= 7'd0;
            end
          end

          TX_WAIT_FDT: begin
            if (!tx_have_byte_q && tx_byte_valid_i) begin
              tx_shift_q     <= {odd_parity(tx_byte_data_i), tx_byte_data_i};
              tx_crc_q       <= crc_a_byte(tx_crc_q, tx_byte_data_i);
              tx_bit_idx_q   <= {1'b0, tx_start_bit_q};
              tx_have_byte_q <= 1'b1;
            end

            if (fdt_hit) begin
              if (tx_have_byte_q || tx_byte_valid_i) begin
                tx_state_q <= TX_SOF;
                tx_tick_q  <= 7'd0;
              end else if (tx_append_crc_q) begin
                tx_shift_q     <= {odd_parity(tx_crc_q[7:0]), tx_crc_q[7:0]};
                tx_bit_idx_q   <= 4'd0;
                tx_crc_stage_q <= 2'd1;
                tx_have_byte_q <= 1'b1;
                tx_state_q     <= TX_SOF;
                tx_tick_q      <= 7'd0;
              end else begin
                tx_state_q <= TX_IDLE;
                tx_done_o  <= 1'b1;
              end
            end
          end

          TX_SOF: begin
            if (tx_tick_q == 7'd127) begin
              tx_tick_q  <= 7'd0;
              tx_state_q <= TX_DATA;
            end else begin
              tx_tick_q <= tx_tick_q + 7'd1;
            end
          end

          TX_DATA: begin
            if (tx_tick_q == 7'd127) begin
              tx_tick_q <= 7'd0;
              if (tx_bit_idx_q < 4'd8) begin
                tx_bit_idx_q <= tx_bit_idx_q + 4'd1;
              end else begin
                tx_bit_idx_q <= 4'd0;
                if (tx_crc_stage_q == 2'd0) begin
                  if (tx_byte_valid_i) begin
                    tx_shift_q <= {odd_parity(tx_byte_data_i), tx_byte_data_i};
                    tx_crc_q   <= crc_a_byte(tx_crc_q, tx_byte_data_i);
                  end else if (tx_append_crc_q) begin
                    tx_shift_q     <= {odd_parity(tx_crc_q[7:0]), tx_crc_q[7:0]};
                    tx_crc_stage_q <= 2'd1;
                  end else begin
                    tx_state_q <= TX_EOF;
                  end
                end else if (tx_crc_stage_q == 2'd1) begin
                  tx_shift_q     <= {odd_parity(tx_crc_q[15:8]), tx_crc_q[15:8]};
                  tx_crc_stage_q <= 2'd2;
                end else begin
                  tx_state_q <= TX_EOF;
                end
              end
            end else begin
              tx_tick_q <= tx_tick_q + 7'd1;
            end
          end

          TX_EOF: begin
            if (tx_tick_q == 7'd127) begin
              tx_tick_q  <= 7'd0;
              tx_state_q <= TX_IDLE;
              tx_done_o  <= 1'b1;
            end else begin
              tx_tick_q <= tx_tick_q + 7'd1;
            end
          end

          default: tx_state_q <= TX_IDLE;
        endcase
      end
    end
  end

endmodule
