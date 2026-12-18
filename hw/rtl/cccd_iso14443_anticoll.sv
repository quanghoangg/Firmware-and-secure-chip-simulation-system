// ISO/IEC 14443-3 Type A anticollision & activation FSM.
// Handles REQA, WUPA, bit-oriented & byte-oriented CL1/CL2 ANTICOLLISION,
// CL1/CL2 SELECT (4-byte single-cascade and 7-byte double-cascade UIDs),
// HLTA, and Layer 4 frame forwarding in ACTIVE state.
module cccd_iso14443_anticoll (
  input  logic        clk_i,
  input  logic        rst_ni,
  input  logic        rf_field_i,
  input  logic        enable_i,
  input  logic        auto_anticoll_i,
  input  logic        uid_7byte_i,
  input  logic [15:0] atqa_i,
  input  logic [7:0]  sak_i,
  input  logic [31:0] uid0_i,
  input  logic [23:0] uid1_i,
  input  logic        go_halt_i,
  input  logic        halt_after_tx_i,

  // RX interface from PHY
  input  logic        rx_frame_start_i,
  input  logic        rx_byte_valid_i,
  input  logic [7:0]  rx_byte_data_i,
  input  logic        rx_frame_done_i,
  input  logic        rx_is_short_i,
  input  logic [6:0]  rx_short_cmd_i,
  input  logic [15:0] rx_byte_cnt_i,
  input  logic [7:0]  rx_last_byte_i,
  input  logic [2:0]  rx_last_bits_i,
  input  logic        rx_crc_ok_i,
  input  logic        rx_parity_err_i,

  // HW Layer 3 TX interface to PHY
  output logic        hw_tx_start_o,
  output logic        hw_tx_append_crc_o,
  output logic [2:0]  hw_tx_start_bit_o,
  output logic        hw_tx_byte_valid_o,
  output logic [7:0]  hw_tx_byte_data_o,
  input  logic        hw_tx_byte_ready_i,
  input  logic        hw_tx_done_i,
  output logic        hw_tx_active_o,

  // Status & Layer 4 forwarding
  output logic [2:0]  state_o,
  output logic        l4_frame_done_o
);

  localparam logic [2:0] StPowerOff    = 3'd0;
  localparam logic [2:0] StIdle        = 3'd1;
  localparam logic [2:0] StReady1      = 3'd2;
  localparam logic [2:0] StReady2      = 3'd3;
  localparam logic [2:0] StActive      = 3'd4;
  localparam logic [2:0] StHalt        = 3'd5;
  localparam logic [2:0] StReady1Star  = 3'd6;
  localparam logic [2:0] StReady2Star  = 3'd7;

  logic [2:0] state_q;
  assign state_o = state_q;

  // Buffer first 9 bytes of incoming frame for Layer 3 command decoding
  logic [7:0] cmd_buf_q [9];
  logic [3:0] cmd_len_q;

  // HW reply buffer (up to 5 bytes: ATQA=2B, UID+BCC=5B, SAK=1B)
  logic [7:0] hw_tx_buf_q [5];
  logic [2:0] hw_tx_idx_q;
  logic [2:0] hw_tx_end_q;
  logic       hw_tx_start_q;
  logic       hw_tx_append_crc_q;
  logic [2:0] hw_tx_start_bit_q;
  logic       hw_tx_active_q;

  assign hw_tx_start_o      = hw_tx_start_q;
  assign hw_tx_append_crc_o = hw_tx_append_crc_q;
  assign hw_tx_start_bit_o  = hw_tx_start_bit_q;
  assign hw_tx_active_o     = hw_tx_active_q;
  assign hw_tx_byte_valid_o = hw_tx_active_q && (hw_tx_idx_q < hw_tx_end_q);
  assign hw_tx_byte_data_o  = (hw_tx_idx_q < 3'd5) ? hw_tx_buf_q[hw_tx_idx_q] : 8'h00;

  // ---------------------------------------------------------------------------
  // Cascade Level 1 and Level 2 5-byte payloads (4 bytes + BCC)
  // ---------------------------------------------------------------------------
  logic [7:0] cl1_bytes [5];
  logic [7:0] cl2_bytes [5];

  always_comb begin
    if (uid_7byte_i) begin
      cl1_bytes[0] = 8'h88;          // Cascade tag CT
      cl1_bytes[1] = uid0_i[7:0];    // uid[0]
      cl1_bytes[2] = uid0_i[15:8];   // uid[1]
      cl1_bytes[3] = uid0_i[23:16];  // uid[2]
    end else begin
      cl1_bytes[0] = uid0_i[7:0];    // uid[0]
      cl1_bytes[1] = uid0_i[15:8];   // uid[1]
      cl1_bytes[2] = uid0_i[23:16];  // uid[2]
      cl1_bytes[3] = uid0_i[31:24];  // uid[3]
    end
    cl1_bytes[4] = cl1_bytes[0] ^ cl1_bytes[1] ^ cl1_bytes[2] ^ cl1_bytes[3];

    cl2_bytes[0] = uid0_i[31:24];    // uid[3]
    cl2_bytes[1] = uid1_i[7:0];      // uid[4]
    cl2_bytes[2] = uid1_i[15:8];     // uid[5]
    cl2_bytes[3] = uid1_i[23:16];    // uid[6]
    cl2_bytes[4] = cl2_bytes[0] ^ cl2_bytes[1] ^ cl2_bytes[2] ^ cl2_bytes[3];
  end

  // ---------------------------------------------------------------------------
  // Layer 3 command decoding
  // ---------------------------------------------------------------------------
  logic       reqa_match, wupa_match, hlta_match;
  logic [3:0] nvb_bytes, nvb_bits;
  logic       nvb_is_anticoll, nvb_len_matches;
  logic [2:0] full_uid_bytes;
  logic [7:0] bit_mask;
  logic       is_cl2_state;
  logic [7:0] active_cl [5];
  logic [7:0] expected_sel;
  logic       anticoll_cmd, select_cmd;
  logic       prefix_match, select_match;

  assign reqa_match = rx_is_short_i && (rx_short_cmd_i == 7'h26);
  assign wupa_match = rx_is_short_i && (rx_short_cmd_i == 7'h52);
  assign hlta_match = !rx_is_short_i && !rx_parity_err_i &&
                      (rx_last_bits_i == 3'd0) && (rx_byte_cnt_i == 16'd4) &&
                      rx_crc_ok_i && (cmd_buf_q[0] == 8'h50) && (cmd_buf_q[1] == 8'h00);

  assign nvb_bytes       = cmd_buf_q[1][7:4];
  assign nvb_bits        = cmd_buf_q[1][3:0];
  assign nvb_is_anticoll = (nvb_bytes >= 4'd2) && (nvb_bytes <= 4'd6) && (nvb_bits <= 4'd7);
  assign nvb_len_matches = (rx_byte_cnt_i == {12'd0, nvb_bytes}) &&
                           (rx_last_bits_i == nvb_bits[2:0]);
  assign full_uid_bytes  = (nvb_bytes >= 4'd2) ? (nvb_bytes[2:0] - 3'd2) : 3'd0;
  assign bit_mask        = (nvb_bits[2:0] == 3'd0) ? 8'h00 : ((8'd1 << nvb_bits[2:0]) - 8'd1);

  assign is_cl2_state = (state_q == StReady2) || (state_q == StReady2Star);
  assign expected_sel = is_cl2_state ? 8'h95 : 8'h93;

  always_comb begin
    for (int i = 0; i < 5; i++) begin
      active_cl[i] = is_cl2_state ? cl2_bytes[i] : cl1_bytes[i];
    end
  end

  assign anticoll_cmd = !rx_is_short_i && !rx_parity_err_i &&
                        (cmd_buf_q[0] == expected_sel) &&
                        nvb_is_anticoll && nvb_len_matches;

  assign select_cmd   = !rx_is_short_i && !rx_parity_err_i &&
                        (rx_last_bits_i == 3'd0) && (rx_byte_cnt_i == 16'd9) &&
                        rx_crc_ok_i && (cmd_buf_q[0] == expected_sel) &&
                        (cmd_buf_q[1] == 8'h70);

  always_comb begin
    prefix_match = 1'b1;
    for (int j = 0; j < 4; j++) begin
      if (j < int'(full_uid_bytes)) begin
        if (cmd_buf_q[2 + j] != active_cl[j]) begin
          prefix_match = 1'b0;
        end
      end
    end
    if (nvb_bits[2:0] != 3'd0) begin
      if (full_uid_bytes < 3'd5) begin
        if ((rx_last_byte_i & bit_mask) != (active_cl[full_uid_bytes] & bit_mask)) begin
          prefix_match = 1'b0;
        end
      end else begin
        prefix_match = 1'b0;
      end
    end
  end

  assign select_match = (cmd_buf_q[2] == active_cl[0]) &&
                        (cmd_buf_q[3] == active_cl[1]) &&
                        (cmd_buf_q[4] == active_cl[2]) &&
                        (cmd_buf_q[5] == active_cl[3]) &&
                        (cmd_buf_q[6] == active_cl[4]);

  // Forward Layer 4 frames to RX FIFO when ACTIVE (or all frames when AUTO_ANTICOLL=0)
  assign l4_frame_done_o = rx_frame_done_i && rf_field_i && enable_i && (
    (!auto_anticoll_i && state_q != StPowerOff) ||
    (auto_anticoll_i && state_q == StActive && !hlta_match && !rx_is_short_i)
  );

  // ---------------------------------------------------------------------------
  // Main Layer 3 FSM & HW reply feeder
  // ---------------------------------------------------------------------------
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      state_q            <= StPowerOff;
      cmd_len_q          <= 4'd0;
      for (int i = 0; i < 9; i++) cmd_buf_q[i] <= 8'h00;
      for (int i = 0; i < 5; i++) hw_tx_buf_q[i] <= 8'h00;
      hw_tx_idx_q        <= 3'd0;
      hw_tx_end_q        <= 3'd0;
      hw_tx_start_q      <= 1'b0;
      hw_tx_append_crc_q <= 1'b0;
      hw_tx_start_bit_q  <= 3'd0;
      hw_tx_active_q     <= 1'b0;
    end else begin
      hw_tx_start_q <= 1'b0;

      if (!rf_field_i || !enable_i) begin
        state_q        <= StPowerOff;
        cmd_len_q      <= 4'd0;
        hw_tx_active_q <= 1'b0;
        hw_tx_idx_q    <= 3'd0;
        hw_tx_end_q    <= 3'd0;
      end else begin
        // Buffer incoming frame bytes
        if (rx_frame_start_i) begin
          cmd_len_q <= 4'd0;
          for (int i = 0; i < 9; i++) cmd_buf_q[i] <= 8'h00;
        end else if (rx_byte_valid_i && cmd_len_q < 4'd9) begin
          cmd_buf_q[cmd_len_q] <= rx_byte_data_i;
          cmd_len_q            <= cmd_len_q + 4'd1;
        end

        // Advance HW TX buffer index when PHY consumes a byte
        if (hw_tx_active_q && hw_tx_byte_ready_i && hw_tx_idx_q < hw_tx_end_q) begin
          hw_tx_idx_q <= hw_tx_idx_q + 3'd1;
        end
        if (hw_tx_active_q && hw_tx_done_i) begin
          hw_tx_active_q <= 1'b0;
        end

        // State transitions
        if (state_q == StPowerOff) begin
          state_q <= StIdle;
        end else if (go_halt_i || halt_after_tx_i) begin
          state_q <= StHalt;
        end else if (auto_anticoll_i && rx_frame_done_i) begin
          case (state_q)
            StIdle: begin
              if (reqa_match || wupa_match) begin
                state_q            <= StReady1;
                hw_tx_buf_q[0]     <= atqa_i[7:0];
                hw_tx_buf_q[1]     <= atqa_i[15:8];
                hw_tx_idx_q        <= 3'd0;
                hw_tx_end_q        <= 3'd2;
                hw_tx_start_bit_q  <= 3'd0;
                hw_tx_append_crc_q <= 1'b0;
                hw_tx_start_q      <= 1'b1;
                hw_tx_active_q     <= 1'b1;
              end else if (hlta_match) begin
                state_q <= StHalt;
              end
            end

            StHalt: begin
              // REQA is strictly ignored in HALT; only WUPA wakes to READY1*
              if (wupa_match) begin
                state_q            <= StReady1Star;
                hw_tx_buf_q[0]     <= atqa_i[7:0];
                hw_tx_buf_q[1]     <= atqa_i[15:8];
                hw_tx_idx_q        <= 3'd0;
                hw_tx_end_q        <= 3'd2;
                hw_tx_start_bit_q  <= 3'd0;
                hw_tx_append_crc_q <= 1'b0;
                hw_tx_start_q      <= 1'b1;
                hw_tx_active_q     <= 1'b1;
              end
            end

            StReady1, StReady1Star: begin
              if (hlta_match) begin
                state_q <= StHalt;
              end else if (wupa_match) begin
                state_q            <= (state_q == StReady1) ? StReady1 : StReady1Star;
                hw_tx_buf_q[0]     <= atqa_i[7:0];
                hw_tx_buf_q[1]     <= atqa_i[15:8];
                hw_tx_idx_q        <= 3'd0;
                hw_tx_end_q        <= 3'd2;
                hw_tx_start_bit_q  <= 3'd0;
                hw_tx_append_crc_q <= 1'b0;
                hw_tx_start_q      <= 1'b1;
                hw_tx_active_q     <= 1'b1;
              end else if (reqa_match) begin
                if (state_q == StReady1) begin
                  state_q            <= StReady1;
                  hw_tx_buf_q[0]     <= atqa_i[7:0];
                  hw_tx_buf_q[1]     <= atqa_i[15:8];
                  hw_tx_idx_q        <= 3'd0;
                  hw_tx_end_q        <= 3'd2;
                  hw_tx_start_bit_q  <= 3'd0;
                  hw_tx_append_crc_q <= 1'b0;
                  hw_tx_start_q      <= 1'b1;
                  hw_tx_active_q     <= 1'b1;
                end else begin
                  state_q <= StHalt;
                end
              end else if (anticoll_cmd) begin
                if (prefix_match) begin
                  for (int i = 0; i < 5; i++) hw_tx_buf_q[i] <= cl1_bytes[i];
                  hw_tx_idx_q        <= full_uid_bytes;
                  hw_tx_end_q        <= 3'd5;
                  hw_tx_start_bit_q  <= nvb_bits[2:0];
                  hw_tx_append_crc_q <= 1'b0;
                  hw_tx_start_q      <= 1'b1;
                  hw_tx_active_q     <= 1'b1;
                end else begin
                  state_q <= (state_q == StReady1) ? StIdle : StHalt;
                end
              end else if (select_cmd) begin
                if (select_match) begin
                  hw_tx_buf_q[0]     <= uid_7byte_i ? 8'h04 : sak_i;
                  hw_tx_idx_q        <= 3'd0;
                  hw_tx_end_q        <= 3'd1;
                  hw_tx_start_bit_q  <= 3'd0;
                  hw_tx_append_crc_q <= 1'b1;
                  hw_tx_start_q      <= 1'b1;
                  hw_tx_active_q     <= 1'b1;
                  if (uid_7byte_i) begin
                    state_q <= (state_q == StReady1) ? StReady2 : StReady2Star;
                  end else begin
                    state_q <= StActive;
                  end
                end else begin
                  state_q <= (state_q == StReady1) ? StIdle : StHalt;
                end
              end else begin
                state_q <= (state_q == StReady1) ? StIdle : StHalt;
              end
            end

            StReady2, StReady2Star: begin
              if (hlta_match) begin
                state_q <= StHalt;
              end else if (wupa_match) begin
                state_q            <= (state_q == StReady2) ? StReady1 : StReady1Star;
                hw_tx_buf_q[0]     <= atqa_i[7:0];
                hw_tx_buf_q[1]     <= atqa_i[15:8];
                hw_tx_idx_q        <= 3'd0;
                hw_tx_end_q        <= 3'd2;
                hw_tx_start_bit_q  <= 3'd0;
                hw_tx_append_crc_q <= 1'b0;
                hw_tx_start_q      <= 1'b1;
                hw_tx_active_q     <= 1'b1;
              end else if (reqa_match) begin
                if (state_q == StReady2) begin
                  state_q            <= StReady1;
                  hw_tx_buf_q[0]     <= atqa_i[7:0];
                  hw_tx_buf_q[1]     <= atqa_i[15:8];
                  hw_tx_idx_q        <= 3'd0;
                  hw_tx_end_q        <= 3'd2;
                  hw_tx_start_bit_q  <= 3'd0;
                  hw_tx_append_crc_q <= 1'b0;
                  hw_tx_start_q      <= 1'b1;
                  hw_tx_active_q     <= 1'b1;
                end else begin
                  state_q <= StHalt;
                end
              end else if (anticoll_cmd && uid_7byte_i) begin
                if (prefix_match) begin
                  for (int i = 0; i < 5; i++) hw_tx_buf_q[i] <= cl2_bytes[i];
                  hw_tx_idx_q        <= full_uid_bytes;
                  hw_tx_end_q        <= 3'd5;
                  hw_tx_start_bit_q  <= nvb_bits[2:0];
                  hw_tx_append_crc_q <= 1'b0;
                  hw_tx_start_q      <= 1'b1;
                  hw_tx_active_q     <= 1'b1;
                end else begin
                  state_q <= (state_q == StReady2) ? StIdle : StHalt;
                end
              end else if (select_cmd && uid_7byte_i) begin
                if (select_match) begin
                  hw_tx_buf_q[0]     <= sak_i;
                  hw_tx_idx_q        <= 3'd0;
                  hw_tx_end_q        <= 3'd1;
                  hw_tx_start_bit_q  <= 3'd0;
                  hw_tx_append_crc_q <= 1'b1;
                  hw_tx_start_q      <= 1'b1;
                  hw_tx_active_q     <= 1'b1;
                  state_q            <= StActive;
                end else begin
                  state_q <= (state_q == StReady2) ? StIdle : StHalt;
                end
              end else begin
                state_q <= (state_q == StReady2) ? StIdle : StHalt;
              end
            end

            StActive: begin
              if (hlta_match) begin
                state_q <= StHalt;
              end
            end

            default: state_q <= StIdle;
          endcase
        end
      end
    end
  end

endmodule
