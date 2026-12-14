module cccd_mont (
  input  logic clk_i,
  input  logic rst_ni,
  input  tlul_pkg::tl_h2d_t tl_i,
  output tlul_pkg::tl_d2h_t tl_o
);
  // Word addresses (byte_offset >> 2) for secworks/modexp (0x000..0x1FF).
  localparam logic [9:0] WordName0          = 10'h000;
  localparam logic [9:0] WordName1          = 10'h001;
  localparam logic [9:0] WordVersion        = 10'h002;
  localparam logic [9:0] WordCtrl           = 10'h008;
  localparam logic [9:0] WordStatus         = 10'h009;
  localparam logic [9:0] WordCyclesHigh     = 10'h010;
  localparam logic [9:0] WordCyclesLow      = 10'h011;
  localparam logic [9:0] WordModulusLength  = 10'h020;
  localparam logic [9:0] WordExponentLength = 10'h021;
  localparam logic [9:0] WordModulusPtrRst  = 10'h030;
  localparam logic [9:0] WordModulusData    = 10'h031;
  localparam logic [9:0] WordExponentPtrRst = 10'h040;
  localparam logic [9:0] WordExponentData   = 10'h041;
  localparam logic [9:0] WordMessagePtrRst  = 10'h050;
  localparam logic [9:0] WordMessageData    = 10'h051;
  localparam logic [9:0] WordResultPtrRst   = 10'h060;
  localparam logic [9:0] WordResultData     = 10'h061;

  // Word addresses (byte_offset >> 2) for 256-bit CIOS multiplier (0x200..0x29F).
  localparam logic [9:0] WordMulCtrl        = 10'h080; // 0x200
  localparam logic [9:0] WordMulStatus      = 10'h081; // 0x204
  localparam logic [9:0] WordMulN0Prime     = 10'h082; // 0x208
  localparam logic [9:0] WordMulCycles      = 10'h083; // 0x20C
  localparam logic [9:0] WordMulABase       = 10'h088; // 0x220..0x23C
  localparam logic [9:0] WordMulBBase       = 10'h090; // 0x240..0x25C
  localparam logic [9:0] WordMulNBase       = 10'h098; // 0x260..0x27C
  localparam logic [9:0] WordMulResBase     = 10'h0A0; // 0x280..0x29C

  logic [11:0] addr;
  logic [9:0]  word_addr;
  logic [2:0]  limb_idx;
  logic        re, we, reg_error;
  logic        modexp_read_valid, modexp_write_valid;
  logic        mul_read_valid, mul_write_valid;
  logic        is_mul_region;
  logic [3:0]  be;
  logic [31:0] wdata, rdata, modexp_rdata, mul_rdata;
  logic        modexp_cs, modexp_we;

  logic        mul_start, mul_ready, mul_done;
  logic [31:0] mul_cycles;
  logic [31:0] mul_n0_prime_q;
  logic [31:0] mul_a_q [8];
  logic [31:0] mul_b_q [8];
  logic [31:0] mul_n_q [8];
  logic [31:0] mul_res [8];

  tlul_adapter_reg #(
    .RegAw(12), .CmdIntgCheck(1'b1), .EnableRspIntgGen(1'b1), .EnableDataIntgGen(1'b1)
  ) u_adapter (
    .clk_i, .rst_ni, .tl_i, .tl_o, .en_ifetch_i(prim_mubi_pkg::MuBi4False),
    .intg_error_o(), .re_o(re), .we_o(we), .addr_o(addr), .wdata_o(wdata), .be_o(be),
    .busy_i(1'b0), .rdata_i(rdata), .error_i(reg_error)
  );

  assign word_addr     = addr[11:2];
  assign limb_idx      = word_addr[2:0];
  assign is_mul_region = (word_addr >= WordMulCtrl);

  always_comb begin
    modexp_read_valid = 1'b0;
    case (word_addr)
      WordName0, WordName1, WordVersion,
      WordCtrl, WordStatus,
      WordCyclesHigh, WordCyclesLow,
      WordModulusLength, WordExponentLength,
      WordModulusData, WordExponentData, WordMessageData, WordResultData:
        modexp_read_valid = 1'b1;
      default: ;
    endcase

    modexp_write_valid = 1'b0;
    case (word_addr)
      WordCtrl,
      WordModulusLength, WordExponentLength,
      WordModulusPtrRst, WordModulusData,
      WordExponentPtrRst, WordExponentData,
      WordMessagePtrRst, WordMessageData,
      WordResultPtrRst:
        modexp_write_valid = (be == 4'hf);
      default: ;
    endcase

    mul_read_valid = 1'b0;
    mul_rdata      = 32'd0;
    if (word_addr == WordMulStatus) begin
      mul_read_valid = 1'b1;
      mul_rdata      = {30'd0, mul_done, mul_ready};
    end else if (word_addr == WordMulN0Prime) begin
      mul_read_valid = 1'b1;
      mul_rdata      = mul_n0_prime_q;
    end else if (word_addr == WordMulCycles) begin
      mul_read_valid = 1'b1;
      mul_rdata      = mul_cycles;
    end else if (word_addr >= WordMulABase && word_addr < WordMulABase + 10'd8) begin
      mul_read_valid = 1'b1;
      mul_rdata      = mul_a_q[limb_idx];
    end else if (word_addr >= WordMulBBase && word_addr < WordMulBBase + 10'd8) begin
      mul_read_valid = 1'b1;
      mul_rdata      = mul_b_q[limb_idx];
    end else if (word_addr >= WordMulNBase && word_addr < WordMulNBase + 10'd8) begin
      mul_read_valid = 1'b1;
      mul_rdata      = mul_n_q[limb_idx];
    end else if (word_addr >= WordMulResBase && word_addr < WordMulResBase + 10'd8) begin
      mul_read_valid = 1'b1;
      mul_rdata      = mul_res[limb_idx];
    end

    mul_write_valid = 1'b0;
    if (be == 4'hf) begin
      if (word_addr == WordMulCtrl || word_addr == WordMulN0Prime ||
          (word_addr >= WordMulABase && word_addr < WordMulABase + 10'd8) ||
          (word_addr >= WordMulBBase && word_addr < WordMulBBase + 10'd8) ||
          (word_addr >= WordMulNBase && word_addr < WordMulNBase + 10'd8)) begin
        mul_write_valid = 1'b1;
      end
    end
  end

  assign reg_error = (re && !(modexp_read_valid || mul_read_valid)) ||
                     (we && !(modexp_write_valid || mul_write_valid));
  assign modexp_cs = !is_mul_region && (re || we) && !reg_error;
  assign modexp_we = !is_mul_region && we && !reg_error;
  assign mul_start = we && !reg_error && (word_addr == WordMulCtrl) && wdata[0];
  assign rdata     = is_mul_region ? mul_rdata : modexp_rdata;

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      mul_n0_prime_q <= 32'd0;
      for (int k = 0; k < 8; k++) begin
        mul_a_q[k] <= 32'd0;
        mul_b_q[k] <= 32'd0;
        mul_n_q[k] <= 32'd0;
      end
    end else if (we && !reg_error && mul_ready) begin
      if (word_addr == WordMulN0Prime) begin
        mul_n0_prime_q <= wdata;
      end else if (word_addr >= WordMulABase && word_addr < WordMulABase + 10'd8) begin
        mul_a_q[limb_idx] <= wdata;
      end else if (word_addr >= WordMulBBase && word_addr < WordMulBBase + 10'd8) begin
        mul_b_q[limb_idx] <= wdata;
      end else if (word_addr >= WordMulNBase && word_addr < WordMulNBase + 10'd8) begin
        mul_n_q[limb_idx] <= wdata;
      end
    end
  end

  // tlul_adapter_reg holds a_ready low during the D-channel response cycle
  // following every request, which gives modexp's synchronous blockmem pointers
  // one idle clock to prefetch mem[ptr_reg] before the next bus read.
  modexp u_modexp (
    .clk        (clk_i),
    .reset_n    (rst_ni),
    .cs         (modexp_cs),
    .we         (modexp_we),
    .address    ({2'b00, word_addr}),
    .write_data (wdata),
    .read_data  (modexp_rdata)
  );

  cccd_mont_mul256 u_mul256 (
    .clk_i      (clk_i),
    .rst_ni     (rst_ni),
    .start_i    (mul_start),
    .ready_o    (mul_ready),
    .done_o     (mul_done),
    .cycles_o   (mul_cycles),
    .n0_prime_i (mul_n0_prime_q),
    .a_i        (mul_a_q),
    .b_i        (mul_b_q),
    .n_i        (mul_n_q),
    .res_o      (mul_res)
  );
endmodule
