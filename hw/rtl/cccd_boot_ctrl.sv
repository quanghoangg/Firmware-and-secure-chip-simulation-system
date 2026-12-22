// Boot control and lifecycle register block (BOOT_CTRL, base 0x4000_C000).
// Implements docs/BOOT_FLOW_SPEC.md Section 7.1:
//   0x00 STATUS        (RO): [0]=BOOT_MODE (masked in PROD), [1]=LOCKED, [2]=FATAL
//   0x04 LIFECYCLE     (RO): Multi-bit lifecycle encoding (DEV=0x5A5A5A5A, PROD=0xA5A5A5A5)
//   0x08 LOCK          (WO): Write 0x69696969 to lock boot configuration until reset
//   0x0C FLASH_EXEC_EN (RW): Multi-bit flash exec enable (0x96969696), locked by LOCK/FATAL
//   0x10 FATAL_FAULT   (WO): Write 0xDEADFA17 to latch boot_fatal_o and lock until reset
//   0x14 BOOT_STAGE    (RW): Telemetry stage register (masked to 0 on read outside DEV)
module cccd_boot_ctrl (
  input  logic             clk_i,
  input  logic             rst_ni,
  input  tlul_pkg::tl_h2d_t tl_i,
  output tlul_pkg::tl_d2h_t tl_o,
  input  logic             boot_mode_i,
  input  logic [31:0]      lifecycle_i,
  output logic             flash_exec_en_o,
  output logic             boot_locked_o,
  output logic             boot_fatal_o
);
  localparam logic [7:0] AddrStatus      = 8'h00;
  localparam logic [7:0] AddrLifecycle   = 8'h04;
  localparam logic [7:0] AddrLock        = 8'h08;
  localparam logic [7:0] AddrFlashExecEn = 8'h0C;
  localparam logic [7:0] AddrFatalFault  = 8'h10;
  localparam logic [7:0] AddrBootStage   = 8'h14;

  localparam logic [31:0] LifecycleDev   = 32'h5A5A_5A5A;
  localparam logic [31:0] LockMagic      = 32'h6969_6969;
  localparam logic [31:0] FlashExecMagic = 32'h9696_9696;
  localparam logic [31:0] FatalMagic     = 32'hDEAD_FA17;

  logic [7:0]  addr;
  logic        re, we, reg_error;
  logic [3:0]  be;
  logic [31:0] wdata, rdata;

  logic        locked_q;
  logic        fatal_fault_q;
  logic [31:0] flash_exec_en_q;
  logic [31:0] boot_stage_q;

  logic        is_dev_lifecycle;
  logic        read_valid, write_valid;

  tlul_adapter_reg #(
    .RegAw            (8),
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

  assign is_dev_lifecycle = (lifecycle_i == LifecycleDev);

  always_comb begin
    read_valid = 1'b0;
    rdata      = 32'h0;
    case (addr)
      AddrStatus: begin
        read_valid = 1'b1;
        rdata      = {29'h0, fatal_fault_q, locked_q, (is_dev_lifecycle && boot_mode_i)};
      end
      AddrLifecycle: begin
        read_valid = 1'b1;
        rdata      = lifecycle_i;
      end
      AddrFlashExecEn: begin
        read_valid = 1'b1;
        rdata      = flash_exec_en_q;
      end
      AddrBootStage: begin
        read_valid = 1'b1;
        rdata      = is_dev_lifecycle ? boot_stage_q : 32'h0;
      end
      default: ;
    endcase

    write_valid = 1'b0;
    if (be == 4'hF) begin
      case (addr)
        AddrLock, AddrFlashExecEn, AddrFatalFault, AddrBootStage:
          write_valid = 1'b1;
        default: ;
      endcase
    end
  end

  assign reg_error = (re && !read_valid) || (we && !write_valid);

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      locked_q        <= 1'b0;
      fatal_fault_q   <= 1'b0;
      flash_exec_en_q <= 32'h0;
      boot_stage_q    <= 32'h0;
    end else if (we && !reg_error) begin
      case (addr)
        AddrLock: begin
          if (wdata == LockMagic) begin
            locked_q <= 1'b1;
          end
        end
        AddrFlashExecEn: begin
          if (!locked_q && !fatal_fault_q) begin
            flash_exec_en_q <= wdata;
          end
        end
        AddrFatalFault: begin
          if (wdata == FatalMagic) begin
            fatal_fault_q   <= 1'b1;
            locked_q        <= 1'b1;
            flash_exec_en_q <= 32'h0;
          end
        end
        AddrBootStage: begin
          if (!locked_q) begin
            boot_stage_q <= wdata;
          end
        end
        default: ;
      endcase
    end
  end

  assign flash_exec_en_o = (flash_exec_en_q == FlashExecMagic) && !fatal_fault_q;
  assign boot_locked_o   = locked_q;
  assign boot_fatal_o    = fatal_fault_q;
endmodule
