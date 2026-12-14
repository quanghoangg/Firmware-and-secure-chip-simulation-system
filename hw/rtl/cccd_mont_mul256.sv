// 256-bit word-serial (32-bit) CIOS Montgomery modular multiplier.
// Computes res_o = a_i * b_i * 2^(-256) mod n_i in constant time (153 cycles)
// using a single 32x32->64-bit MAC datapath.
// All 256-bit operands use little-endian 32-bit word order (index 0 is LSW).
module cccd_mont_mul256 (
  input  logic        clk_i,
  input  logic        rst_ni,
  input  logic        start_i,
  output logic        ready_o,
  output logic        done_o,
  output logic [31:0] cycles_o,
  input  logic [31:0] n0_prime_i,
  input  logic [31:0] a_i [8],
  input  logic [31:0] b_i [8],
  input  logic [31:0] n_i [8],
  output logic [31:0] res_o [8]
);
  typedef enum logic [2:0] {
    StIdle     = 3'd0,
    StMulA     = 3'd1,
    StCalcM    = 3'd2,
    StMulN     = 3'd3,
    StShiftTop = 3'd4,
    StSub      = 3'd5,
    StSelect   = 3'd6
  } state_e;

  state_e      state_q;
  logic        done_q;
  logic [31:0] cycles_q;
  logic [2:0]  idx_i, idx_j;
  logic [31:0] t [8];
  logic [31:0] d [8];
  logic [31:0] t8, carry, m_reg;
  logic        t9, borrow;

  logic [31:0] mul_lhs, mul_rhs, mul_add1, mul_add2;
  logic [63:0] mac_out;
  logic [32:0] top_sum, shift_sum, sub_res;
  logic [2:0]  idx_j_m1;
  logic        do_sub;

  always_comb begin
    mul_lhs  = 32'd0;
    mul_rhs  = 32'd0;
    mul_add1 = 32'd0;
    mul_add2 = 32'd0;
    case (state_q)
      StMulA: begin
        mul_lhs  = a_i[idx_j];
        mul_rhs  = b_i[idx_i];
        mul_add1 = t[idx_j];
        mul_add2 = carry;
      end
      StCalcM: begin
        mul_lhs  = t[0];
        mul_rhs  = n0_prime_i;
      end
      StMulN: begin
        mul_lhs  = m_reg;
        mul_rhs  = n_i[idx_j];
        mul_add1 = t[idx_j];
        mul_add2 = carry;
      end
      default: ;
    endcase
  end

  assign mac_out   = ({32'd0, mul_lhs} * {32'd0, mul_rhs}) +
                     {32'd0, mul_add1} + {32'd0, mul_add2};
  assign top_sum   = {1'b0, t8} + {1'b0, carry};
  assign shift_sum = {t9, t8} + {1'b0, carry};
  assign sub_res   = {1'b0, t[idx_j]} - {1'b0, n_i[idx_j]} - {32'd0, borrow};
  assign idx_j_m1  = idx_j - 3'd1;
  assign do_sub    = t8[0] || !borrow;

  assign ready_o   = (state_q == StIdle);
  assign done_o    = done_q;
  assign cycles_o  = cycles_q;

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      state_q  <= StIdle;
      done_q   <= 1'b0;
      cycles_q <= 32'd0;
      idx_i    <= 3'd0;
      idx_j    <= 3'd0;
      t8       <= 32'd0;
      t9       <= 1'b0;
      carry    <= 32'd0;
      m_reg    <= 32'd0;
      borrow   <= 1'b0;
      for (int k = 0; k < 8; k++) begin
        t[k]     <= 32'd0;
        d[k]     <= 32'd0;
        res_o[k] <= 32'd0;
      end
    end else begin
      if (state_q != StIdle) begin
        cycles_q <= cycles_q + 32'd1;
      end

      case (state_q)
        StIdle: begin
          if (start_i) begin
            done_q   <= 1'b0;
            cycles_q <= 32'd0;
            idx_i    <= 3'd0;
            idx_j    <= 3'd0;
            t8       <= 32'd0;
            t9       <= 1'b0;
            carry    <= 32'd0;
            m_reg    <= 32'd0;
            borrow   <= 1'b0;
            for (int k = 0; k < 8; k++) begin
              t[k] <= 32'd0;
            end
            state_q <= StMulA;
          end
        end

        StMulA: begin
          t[idx_j] <= mac_out[31:0];
          carry    <= mac_out[63:32];
          if (idx_j == 3'd7) begin
            idx_j   <= 3'd0;
            state_q <= StCalcM;
          end else begin
            idx_j <= idx_j + 3'd1;
          end
        end

        StCalcM: begin
          t8      <= top_sum[31:0];
          t9      <= top_sum[32];
          m_reg   <= mac_out[31:0];
          carry   <= 32'd0;
          idx_j   <= 3'd0;
          state_q <= StMulN;
        end

        StMulN: begin
          if (idx_j != 3'd0) begin
            t[idx_j_m1] <= mac_out[31:0];
          end
          carry <= mac_out[63:32];
          if (idx_j == 3'd7) begin
            idx_j   <= 3'd0;
            state_q <= StShiftTop;
          end else begin
            idx_j <= idx_j + 3'd1;
          end
        end

        StShiftTop: begin
          t[7]  <= shift_sum[31:0];
          t8    <= {31'd0, shift_sum[32]};
          t9    <= 1'b0;
          carry <= 32'd0;
          idx_j <= 3'd0;
          if (idx_i == 3'd7) begin
            borrow  <= 1'b0;
            state_q <= StSub;
          end else begin
            idx_i   <= idx_i + 3'd1;
            state_q <= StMulA;
          end
        end

        StSub: begin
          d[idx_j] <= sub_res[31:0];
          borrow   <= sub_res[32];
          if (idx_j == 3'd7) begin
            idx_j   <= 3'd0;
            state_q <= StSelect;
          end else begin
            idx_j <= idx_j + 3'd1;
          end
        end

        StSelect: begin
          for (int k = 0; k < 8; k++) begin
            res_o[k] <= do_sub ? d[k] : t[k];
          end
          done_q  <= 1'b1;
          state_q <= StIdle;
        end

        default: begin
          state_q <= StIdle;
        end
      endcase
    end
  end
endmodule
