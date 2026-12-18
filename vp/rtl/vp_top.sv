module vp_top (
  input logic clk_i,
  input logic rst_ni,
  input logic boot_mode_i,
  input logic card_clk_i,
  input logic card_rst_ni,
  input logic reader_drive_low_i,
  output logic contact_io_o,
  input logic rf_clk_i,
  input logic rf_field_i,
  input logic rf_rx_i,
  output logic rf_tx_o,
  output logic cpu_fault_o
);
  import cccd_soc_pkg::*;

  logic uart_rx, uart_tx;
  logic uart1_rx, uart1_tx;
  logic card_io, card_io_en;
  // One digital, pulled-up I/O line shared by the reader and card.
  assign contact_io_o = !reader_drive_low_i && (!card_io_en || card_io);
  logic entropy_rng_enable;
  logic [3:0] entropy_rng_bits;

  // Simulation-only noise source. The entropy_src health tests and conditioner
  // consume these pseudo-random samples through the normal hardware interface.
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) entropy_rng_bits <= '0;
    else if (entropy_rng_enable) entropy_rng_bits <= 4'($urandom);
  end

  cccd_top u_chip (
    .clk_i, .rst_ni, .cpu_fault_o,
    .uart_rx_i(uart_rx), .uart_tx_o(uart_tx),
    .uart1_rx_i(uart1_rx), .uart1_tx_o(uart1_tx),
    .boot_mode_i,
    .card_clk_i, .card_rst_ni, .card_io_i(contact_io_o),
    .card_io_o(card_io), .card_io_en_o(card_io_en),
    .rf_clk_i, .rf_field_i, .rf_rx_i, .rf_tx_o,
    .entropy_rng_enable_o(entropy_rng_enable),
    .entropy_rng_valid_i(entropy_rng_enable), .entropy_rng_bits_i(entropy_rng_bits)
  );

  uartdpi #(.FREQ(ClockHz), .BAUD(UartBaud), .NAME("uart0")) u_uart (
    .clk_i, .rst_ni, .active(1'b1),
    .tx_o(uart_rx), .rx_i(uart_tx)
  );

  uartdpi #(.FREQ(ClockHz), .BAUD(UartBaud), .NAME("uart1")) u_uart1 (
    .clk_i, .rst_ni, .active(1'b1),
    .tx_o(uart1_rx), .rx_i(uart1_tx)
  );

`ifdef CCCD_AES_ROUND_TRACE
  import "DPI-C" function int uartdpi_write(input chandle ctx, input int data);

  // Observe the masked cipher datapath in the AES example VP only.
  `define CCCD_AES_CIPHER u_chip.u_aes.u_aes_core.u_aes_cipher_core
  logic [3:0] aes_round;

  function automatic void write_trace(input string message);
    for (int i = 0; i < message.len(); ++i) begin
      void'(uartdpi_write(u_uart1.ctx, int'(message[i])));
    end
  endfunction

  function automatic void print_aes_round(input logic [3:0] round_number);
    logic [127:0] state;
    logic [127:0] hex_order;
    // XOR the two shares and print the state in the AES input byte order.
    state = aes_pkg::aes_transpose(`CCCD_AES_CIPHER.state_o[0] ^
                                  `CCCD_AES_CIPHER.state_o[1]);
    for (int i = 0; i < 16; ++i) begin
      hex_order[127 - 8*i -: 8] = state[8*i +: 8];
    end
    write_trace($sformatf(" %0d%0d   | %032x\r\n",
                         int'(round_number) / 10, int'(round_number) % 10, hex_order));
  endfunction

  always @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      aes_round <= '0;
    end else if (`CCCD_AES_CIPHER.state_we == aes_pkg::SP2V_HIGH &&
                 `CCCD_AES_CIPHER.state_sel == aes_pkg::STATE_INIT) begin
      aes_round <= '0;
    end else if (`CCCD_AES_CIPHER.crypt_o == aes_pkg::SP2V_HIGH &&
                 `CCCD_AES_CIPHER.op_i == aes_pkg::CIPH_FWD &&
                 `CCCD_AES_CIPHER.key_len_i == aes_pkg::AES_128 &&
                 u_chip.u_aes.u_aes_core.aes_mode_q == aes_pkg::AES_ECB) begin
      if (`CCCD_AES_CIPHER.state_we == aes_pkg::SP2V_HIGH &&
          `CCCD_AES_CIPHER.state_sel == aes_pkg::STATE_ROUND) begin
        if (aes_round == 0) begin
          write_trace({"Round | State after AddRoundKey\r\n",
                       "------+---------------------------------\r\n"});
        end
        print_aes_round(aes_round);
        aes_round <= aes_round + 1'b1;
      end else if (`CCCD_AES_CIPHER.out_valid_o == aes_pkg::SP2V_HIGH &&
                   `CCCD_AES_CIPHER.out_ready_i == aes_pkg::SP2V_HIGH &&
                   `CCCD_AES_CIPHER.add_rk_sel == aes_pkg::ADD_RK_FINAL) begin
        // The final round goes straight to the output and is never latched as state.
        print_aes_round(aes_round);
      end
    end
  end
  `undef CCCD_AES_CIPHER
`endif

  // The VP executable supplies the ROM contents before the first clock edge.
  import "DPI-C" pure function int unsigned cccd_boot_rom_word(input int unsigned index);
  initial begin
    for (int unsigned index = 0; index < RomSize / 4; index++) begin
      u_chip.u_rom.mem[index] = cccd_boot_rom_word(index);
    end
  end

  // The generic macro has two banks of 64-bit data words plus metadata.
  // Only the data partition is preloaded. Runtime accesses go through the PHY.
  `define CCCD_FLASH_BANK(n) u_chip.u_flash_ctrl.u_eflash.u_flash.gen_prim_flash_banks[n].u_prim_flash_bank.u_mem
  export "DPI-C" function cccd_load_flash;
  function automatic int cccd_load_flash(input string path);
    localparam int BankBytes = flash_ctrl_reg_pkg::BytesPerBank;
    byte unsigned image[FlashSize];
    logic [flash_phy_pkg::FullDataWidth-1:0] word_data;
    int fd, count;
    fd = $fopen(path, "rb");
    if (fd == 0) return 0;
    count = $fread(image, fd);
    if (count == 0 || $fgetc(fd) != -1) begin
      $fclose(fd);
      return 0;
    end
    $fclose(fd);
    for (int off = 0; off < FlashSize; off += 8) begin
      word_data = '1;
      for (int lane = 0; lane < 8; lane++) begin
        if (off + lane < count) word_data[8*lane +: 8] = image[off+lane];
      end
      if (off < BankBytes) `CCCD_FLASH_BANK(0).mem[off/8] = word_data;
      else `CCCD_FLASH_BANK(1).mem[(off-BankBytes)/8] = word_data;
    end
    return 1;
  endfunction
  `undef CCCD_FLASH_BANK
endmodule
