module vp_top (
  input logic clk_i,
  input logic rst_ni,
  output logic cpu_fault_o
);
  import honhon_soc_pkg::*;

  logic uart_rx, uart_tx;
  logic entropy_rng_enable;
  logic [3:0] entropy_rng_bits;

  // Simulation-only noise source. The entropy_src health tests and conditioner
  // consume these pseudo-random samples through the normal hardware interface.
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) entropy_rng_bits <= '0;
    else if (entropy_rng_enable) entropy_rng_bits <= 4'($urandom);
  end

  honhon_top u_chip (
    .clk_i, .rst_ni, .cpu_fault_o,
    .uart_rx_i(uart_rx), .uart_tx_o(uart_tx),
    .entropy_rng_enable_o(entropy_rng_enable),
    .entropy_rng_valid_i(entropy_rng_enable), .entropy_rng_bits_i(entropy_rng_bits)
  );

  uartdpi #(.FREQ(ClockHz), .BAUD(UartBaud)) u_uart (
    .clk_i, .rst_ni, .active(1'b1),
    .tx_o(uart_rx), .rx_i(uart_tx)
  );

  export "DPI-C" task honhon_load_rom;
  task honhon_load_rom(input string path);
    u_chip.u_rom.simutil_memload(path);
  endtask
endmodule
