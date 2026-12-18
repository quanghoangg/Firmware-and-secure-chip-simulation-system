module cccd_bus (
  input logic clk_i,
  input logic rst_ni,
  input tlul_pkg::tl_h2d_t host_i [2],
  output tlul_pkg::tl_d2h_t host_o [2],
  output tlul_pkg::tl_h2d_t device_o [cccd_soc_pkg::NumDevices],
  input tlul_pkg::tl_d2h_t device_i [cccd_soc_pkg::NumDevices]
);
  import cccd_soc_pkg::*;
  import tlul_pkg::*;

  tl_h2d_t request;
  tl_d2h_t response;
  localparam int SelectWidth = $clog2(NumDevices + 1);
  // Register the ports with internal TL-UL sockets to break ready/valid paths.
  localparam bit [NumDevices-1:0] DevicePass =
      ~((NumDevices'(1) << HmacDevice) | (NumDevices'(1) << KmacDevice) |
        (NumDevices'(1) << FlashMemDevice) | (NumDevices'(1) << FlashCtrlDevice) |
        (NumDevices'(1) << OtbnDevice));
  logic [SelectWidth-1:0] select_device;

  tlul_socket_m1 #(.M(2)) u_arbiter (
    .clk_i, .rst_ni,
    .tl_h_i(host_i), .tl_h_o(host_o),
    .tl_d_o(request), .tl_d_i(response)
  );

  always_comb begin
    if (request.a_address >= RomBase && request.a_address < RomBase + RomSize) begin
      select_device = SelectWidth'(0);
    end else if (request.a_address >= SramBase && request.a_address < SramBase + SramSize) begin
      select_device = SelectWidth'(1);
    end else if (request.a_address >= FlashBase && request.a_address < FlashBase + FlashSize) begin
      select_device = SelectWidth'(FlashMemDevice);
    end else if (request.a_address >= FlashCtrlBase &&
                 request.a_address < FlashCtrlBase + FlashCtrlSize) begin
      select_device = SelectWidth'(FlashCtrlDevice);
    end else if (request.a_address >= Uart0Base && request.a_address < Uart0Base + Uart0Size) begin
      select_device = SelectWidth'(2);
    end else if (request.a_address >= AesBase && request.a_address < AesBase + AesSize) begin
      select_device = SelectWidth'(3);
    end else if (request.a_address >= HmacBase && request.a_address < HmacBase + HmacSize) begin
      select_device = SelectWidth'(HmacDevice);
    end else if (request.a_address >= KmacBase && request.a_address < KmacBase + KmacSize) begin
      select_device = SelectWidth'(KmacDevice);
    end else if (request.a_address >= EntropySrcBase &&
                 request.a_address < EntropySrcBase + EntropySrcSize) begin
      select_device = SelectWidth'(EntropySrcDevice);
    end else if (request.a_address >= CsrngBase && request.a_address < CsrngBase + CsrngSize) begin
      select_device = SelectWidth'(CsrngDevice);
    end else if (request.a_address >= EdnBase && request.a_address < EdnBase + EdnSize) begin
      select_device = SelectWidth'(EdnDevice);
    end else if (request.a_address >= OtbnBase && request.a_address < OtbnBase + OtbnSize) begin
      select_device = SelectWidth'(OtbnDevice);
    end else if (request.a_address >= Iso7816Base &&
                 request.a_address < Iso7816Base + Iso7816Size) begin
      select_device = SelectWidth'(Iso7816Device);
    end else if (request.a_address >= MontBase &&
                 request.a_address < MontBase + MontSize) begin
      select_device = SelectWidth'(MontDevice);
    end else if (request.a_address >= Uart1Base &&
                 request.a_address < Uart1Base + Uart1Size) begin
      select_device = SelectWidth'(Uart1Device);
    end else if (request.a_address >= BootCtrlBase &&
                 request.a_address < BootCtrlBase + BootCtrlSize) begin
      select_device = SelectWidth'(BootCtrlDevice);
    end else if (request.a_address >= Iso14443Base &&
                 request.a_address < Iso14443Base + Iso14443Size) begin
      select_device = SelectWidth'(Iso14443Device);
    end else begin
      select_device = SelectWidth'(NumDevices);
    end
  end

  tlul_socket_1n #(.N(NumDevices), .DReqPass(DevicePass), .DRspPass(DevicePass)) u_decoder (
    .clk_i, .rst_ni,
    .tl_h_i(request), .tl_h_o(response),
    .tl_d_o(device_o), .tl_d_i(device_i),
    .dev_select_i(select_device)
  );
endmodule
