module cccd_iso7816 (
  input  logic clk_i,
  input  logic rst_ni,
  input  tlul_pkg::tl_h2d_t tl_i,
  output tlul_pkg::tl_d2h_t tl_o,
  input  logic card_clk_i,
  input  logic card_rst_ni,
  input  logic card_io_i,
  output logic card_io_o,
  output logic card_io_en_o
);
  logic session_reset_n, bus_session_n, card_session_n;
  assign session_reset_n = rst_ni && card_rst_ni;
  prim_flop_2sync #(.Width(1)) u_bus_reset (
    .clk_i, .rst_ni(session_reset_n), .d_i(1'b1), .q_o(bus_session_n)
  );
  prim_flop_2sync #(.Width(1)) u_card_reset (
    .clk_i(card_clk_i), .rst_ni(session_reset_n), .d_i(1'b1), .q_o(card_session_n)
  );

  localparam logic [11:0] StatusAddr = 12'h000;
  localparam logic [11:0] RxDataAddr = 12'h004;
  localparam logic [11:0] TxDataAddr = 12'h008;
  logic [11:0] addr;
  logic re, we, reg_error;
  logic [3:0] be;
  logic [31:0] wdata, rdata;

  logic atr_done_card, atr_done_bus, rx_overrun_card, rx_overrun_bus;
  logic rx_valid_card, rx_ready_card, rx_valid_bus;
  logic [8:0] rx_data_card, rx_data_bus;
  logic tx_ready_bus, tx_valid_card, tx_ready_card;
  logic [7:0] tx_data_card;

  tlul_adapter_reg #(
    .RegAw(12), .CmdIntgCheck(1'b1), .EnableRspIntgGen(1'b1), .EnableDataIntgGen(1'b1)
  ) u_adapter (
    .clk_i, .rst_ni, .tl_i, .tl_o, .en_ifetch_i(prim_mubi_pkg::MuBi4False),
    .intg_error_o(), .re_o(re), .we_o(we), .addr_o(addr), .wdata_o(wdata), .be_o(be),
    .busy_i(1'b0), .rdata_i(rdata), .error_i(reg_error)
  );

  assign reg_error = (re && addr != StatusAddr && addr != RxDataAddr) ||
                     (we && (addr != TxDataAddr || !be[0]));
  always_comb begin
    rdata = '0;
    case (addr)
      StatusAddr: begin
        rdata[0] = bus_session_n;
        rdata[1] = atr_done_bus;
        rdata[2] = bus_session_n && rx_valid_bus;
        rdata[3] = bus_session_n && tx_ready_bus;
        rdata[4] = rx_overrun_bus;
      end
      RxDataAddr: if (bus_session_n && rx_valid_bus) begin
        rdata[31] = 1'b1;
        rdata[8:0] = rx_data_bus;
      end
      default: ;
    endcase
  end

  prim_flop_2sync #(.Width(2)) u_card_status (
    .clk_i, .rst_ni(bus_session_n), .d_i({rx_overrun_card, atr_done_card}),
    .q_o({rx_overrun_bus, atr_done_bus})
  );

  // Buffer a complete T=0 command header even if the CPU is still in ROM.
  prim_fifo_async #(.Width(9), .Depth(8)) u_rx_fifo (
    .clk_wr_i(card_clk_i), .rst_wr_ni(card_session_n),
    .wvalid_i(rx_valid_card), .wready_o(rx_ready_card), .wdata_i(rx_data_card), .wdepth_o(),
    .clk_rd_i(clk_i), .rst_rd_ni(bus_session_n), .rvalid_o(rx_valid_bus),
    .rready_i(bus_session_n && re && addr == RxDataAddr), .rdata_o(rx_data_bus), .rdepth_o()
  );
  prim_fifo_async #(.Width(8), .Depth(8)) u_tx_fifo (
    .clk_wr_i(clk_i), .rst_wr_ni(bus_session_n),
    .wvalid_i(bus_session_n && we && addr == TxDataAddr && be[0]), .wready_o(tx_ready_bus),
    .wdata_i(wdata[7:0]), .wdepth_o(),
    .clk_rd_i(card_clk_i), .rst_rd_ni(card_session_n),
    .rvalid_o(tx_valid_card), .rready_i(tx_ready_card), .rdata_o(tx_data_card), .rdepth_o()
  );

  cccd_iso7816_serial u_serial (
    .clk_i(card_clk_i), .rst_ni(card_session_n), .io_i(card_io_i), .io_o(card_io_o),
    .io_en_o(card_io_en_o), .atr_done_o(atr_done_card),
    .tx_valid_i(tx_valid_card), .tx_data_i(tx_data_card), .tx_ready_o(tx_ready_card),
    .rx_valid_o(rx_valid_card), .rx_data_o(rx_data_card), .rx_ready_i(rx_ready_card),
    .rx_overrun_o(rx_overrun_card)
  );
endmodule
