`ifndef CCCD_CLOCK_HZ
  `define CCCD_CLOCK_HZ 7372800
`endif
`ifndef CCCD_UART_BAUD
  `define CCCD_UART_BAUD 115200
`endif

module vp_top (
  input  logic        clk_i,
  input  logic        rst_ni,
  input  logic        boot_mode_i,
  input  logic [31:0] lifecycle_i,
  input  logic        card_clk_i,
  input  logic        card_rst_ni,
  input  logic        reader_drive_low_i,
  output logic        contact_io_o,
  input  logic        rf_clk_i,
  input  logic        rf_field_i,
  input  logic        rf_rx_i,
  output logic        rf_tx_o,
  output logic        boot_fatal_o,
  output logic        cpu_fault_o
);
  localparam int unsigned ClockHz  = `CCCD_CLOCK_HZ;
  localparam int unsigned UartBaud = `CCCD_UART_BAUD;

  logic uart0_rx, uart0_tx;
  logic uart1_rx, uart1_tx;
  logic card_io, card_io_en;

  // One digital, pulled-up I/O line shared by the reader and card.
  assign contact_io_o = !reader_drive_low_i && (!card_io_en || card_io);

  soc_wrapper u_soc (
    .clk_i,
    .rst_ni,
    .boot_mode_i,
    .lifecycle_i,
    .boot_fatal_o,
    .cpu_fault_o,
    .uart0_rx_i(uart0_rx),
    .uart0_tx_o(uart0_tx),
    .uart1_rx_i(uart1_rx),
    .uart1_tx_o(uart1_tx),
    .card_clk_i,
    .card_rst_ni,
    .card_io_i(contact_io_o),
    .card_io_o(card_io),
    .card_io_en_o(card_io_en),
    .rf_clk_i,
    .rf_field_i,
    .rf_rx_i,
    .rf_tx_o
  );

  uartdpi #(.FREQ(ClockHz), .BAUD(UartBaud), .NAME("uart0")) u_uart (
    .clk_i, .rst_ni, .active(1'b1),
    .tx_o(uart0_rx), .rx_i(uart0_tx)
  );

  uartdpi #(.FREQ(ClockHz), .BAUD(UartBaud), .NAME("uart1")) u_uart1 (
    .clk_i, .rst_ni, .active(1'b1),
    .tx_o(uart1_rx), .rx_i(uart1_tx)
  );
endmodule
