// ISO/IEC 7816 contact serial engine for direct convention and the default ETU.
// T=0 procedure bytes and application commands are handled by software.
module cccd_iso7816_serial (
  input  logic clk_i,
  input  logic rst_ni,
  input  logic io_i,
  output logic io_o,
  output logic io_en_o,
  output logic atr_done_o,
  input  logic tx_valid_i,
  input  logic [7:0] tx_data_i,
  output logic tx_ready_o,
  output logic rx_valid_o,
  output logic [8:0] rx_data_o,
  input  logic rx_ready_i,
  output logic rx_overrun_o
);
  localparam int Etu = 372;
  localparam int AtrDelay = 512;
  localparam int GuardAfterRx = Etu + Etu / 2;
  localparam int TickWidth = $clog2(Etu);
  localparam int DelayWidth = $clog2(AtrDelay + 1);
  localparam int GuardWidth = $clog2(GuardAfterRx + 1);

  logic io_sync, io_previous_q;
  prim_flop_2sync #(.Width(1), .ResetValue(1'b1)) u_io_sync (
    .clk_i, .rst_ni, .d_i(io_i), .q_o(io_sync)
  );

  logic [DelayWidth-1:0] atr_delay_q;
  logic [1:0] atr_index_q;
  logic start_tx, tx_busy_q;
  logic [7:0] tx_byte;
  logic [9:0] tx_shift_q;
  logic [3:0] tx_bit_q;
  logic [TickWidth-1:0] tx_ticks_q;

  logic rx_busy_q, rx_parity_error_q;
  logic [3:0] rx_bit_q;
  logic [TickWidth-1:0] rx_ticks_q;
  logic [GuardWidth-1:0] rx_guard_q;
  logic [7:0] rx_shift_q;

  // The fixed ATR begins independently of Ibex and remains available while
  // Boot ROM verifies the firmware. 3B 00 advertises default direct T=0.
  assign start_tx = !tx_busy_q && !rx_busy_q && rx_guard_q == 0 && io_sync &&
      ((!atr_done_o && atr_index_q < 2 && atr_delay_q == DelayWidth'(AtrDelay)) ||
       (atr_done_o && tx_valid_i));
  assign tx_byte = atr_done_o ? tx_data_i : (atr_index_q == 0 ? 8'h3b : 8'h00);
  assign tx_ready_o = start_tx && atr_done_o;
  assign io_o = tx_shift_q[0];
  assign io_en_o = rst_ni && tx_busy_q && tx_bit_q < 10;

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      atr_delay_q <= '0;
      atr_index_q <= '0;
      atr_done_o <= 1'b0;
      tx_busy_q <= 1'b0;
      tx_shift_q <= '1;
      tx_bit_q <= '0;
      tx_ticks_q <= '0;
    end else begin
      if (atr_delay_q < DelayWidth'(AtrDelay)) atr_delay_q <= atr_delay_q + 1'b1;
      if (atr_index_q == 2 && !tx_busy_q) atr_done_o <= 1'b1;
      if (start_tx) begin
        if (!atr_done_o) atr_index_q <= atr_index_q + 1'b1;
        tx_busy_q <= 1'b1;
        tx_shift_q <= {^tx_byte, tx_byte, 1'b0};
        tx_bit_q <= '0;
        tx_ticks_q <= TickWidth'(Etu - 1);
      end else if (tx_busy_q) begin
        if (tx_ticks_q != 0) begin
          tx_ticks_q <= tx_ticks_q - 1'b1;
        end else if (tx_bit_q == 11) begin
          tx_busy_q <= 1'b0;
        end else begin
          tx_bit_q <= tx_bit_q + 1'b1;
          tx_shift_q <= {1'b1, tx_shift_q[9:1]};
          tx_ticks_q <= TickWidth'(Etu - 1);
        end
      end
    end
  end

  // Sample at the centre of the start, data, parity and idle intervals.
  // A bad character is tagged in the FIFO so software can abandon the session.
  assign rx_valid_o = rx_busy_q && rx_ticks_q == 0 && rx_bit_q == 10;
  assign rx_data_o = {rx_parity_error_q || !io_sync, rx_shift_q};

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      io_previous_q <= 1'b1;
      rx_busy_q <= 1'b0;
      rx_bit_q <= '0;
      rx_ticks_q <= '0;
      rx_guard_q <= '0;
      rx_shift_q <= '0;
      rx_parity_error_q <= 1'b0;
      rx_overrun_o <= 1'b0;
    end else begin
      io_previous_q <= io_sync;
      if (rx_guard_q != 0) rx_guard_q <= rx_guard_q - 1'b1;
      if (!rx_busy_q) begin
        if (atr_done_o && !tx_busy_q && !start_tx && io_previous_q && !io_sync) begin
          rx_busy_q <= 1'b1;
          rx_bit_q <= '0;
          rx_ticks_q <= TickWidth'(Etu / 2 - 1);
        end
      end else if (rx_ticks_q != 0) begin
        rx_ticks_q <= rx_ticks_q - 1'b1;
      end else begin
        rx_bit_q <= rx_bit_q + 1'b1;
        rx_ticks_q <= TickWidth'(Etu - 1);
        case (rx_bit_q)
          0: if (io_sync) rx_busy_q <= 1'b0;
          1, 2, 3, 4, 5, 6, 7, 8: rx_shift_q <= {io_sync, rx_shift_q[7:1]};
          9: rx_parity_error_q <= io_sync != ^rx_shift_q;
          10: begin
            rx_busy_q <= 1'b0;
            rx_guard_q <= GuardWidth'(GuardAfterRx);
            if (!rx_ready_i) rx_overrun_o <= 1'b1;
          end
          default: rx_busy_q <= 1'b0;
        endcase
      end
    end
  end
endmodule
