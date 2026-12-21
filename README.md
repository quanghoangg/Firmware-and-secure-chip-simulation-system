# cccd

cccd là SoC RV32 với Ibex, TL-UL, Boot ROM, flash, SRAM và các IP dual-UART (`UART0` nạp bootloader, `UART1` console/log), AES, HMAC/SHA-2, KMAC/SHA-3, `entropy_src`, CSRNG, EDN, OTBN từ OpenTitan cùng các khối thẻ thông minh Dual-Interface (ISO 7816 contact và ISO 14443A contactless 13,56 MHz với Layer 2/3 phần cứng + Layer 4 T=CL), Montgomery (`modexp` + CIOS `Mul256`) và `BOOT_CTRL`. Sau reset, Ibex chạy Boot ROM (tích hợp UART Bootloader v1 và tùy chọn Fast Secure Boot ECDSA-P256) rồi thực thi firmware trực tiếp từ flash. VP là chương trình mô phỏng Verilator chạy độc lập trên Linux.

## Build và chạy

Toàn bộ RTL IP cần thiết (Ibex, TL-UL, UART, AES, HMAC, KMAC, `entropy_src`, CSRNG, EDN, `flash_ctrl`, OTBN, `modexp`, `prim`/`support`) đã được vendor trực tiếp vào `hw/ip/<tên_ip>/rtl/` (giữ nguyên tên tệp gốc), khai báo tập trung qua `hw/soc_rtl.cmake` (cùng `cmake/cccd-rtl.cmake`, có thể ghi đè bằng `-DCCCD_SOC_RTL_CMAKE=...` khi hoán đổi SoC/RTL), và cấu hình bản đồ bộ nhớ/clock/UART từ nguồn duy nhất `soc/soc_config.json` (`soc/sync_soc_config.py`) — hoàn toàn tự chứa trong repo, không phụ thuộc submodule hay thư viện ngoài. Kiến trúc build tách hoàn toàn 100% phần mô phỏng **VP** (`vp/`) khỏi phần **SDK firmware** (`sw/`, `sw/example/*`):

- **Build VP (`vp/`)**: cần CMake 3.24+, Ninja, Python 3, trình biên dịch C++17, Verilator (đã kiểm tra với Verilator 5.048), LLVM hỗ trợ RISC-V (`clang`, `ld.lld`) và `llvm-objcopy` hoặc GNU `objcopy`. VP tự build và nhúng Boot ROM của riêng nó từ `vp/boot_rom/` cùng khóa công khai tĩnh `vp/boot_key.h` (không cần khóa riêng).
- **Build firmware (`sw/example/<name>/`)**: **không phụ thuộc Verilator hay trình biên dịch C++ host** — chỉ cần CMake 3.24+, Ninja, Python 3 (stdlib, không cần `pyserial`), LLVM RISC-V (`clang`, `ld.lld`, `llvm-objcopy`/`objcopy`), và `openssl` khi bật Secure Boot.

Quy trình gồm 2 bước độc lập:

### Bước 1: Build và chạy VP một lần

Từ thư mục `vp/`, một lệnh duy nhất sẽ tự cấu hình, build `cccd-vp` và khởi chạy thẳng vào giao diện điều khiển `vp:>> `:

```sh
cd vp
cmake --workflow --preset build
```

Hoặc bản VP có bật **Secure Boot**:

```sh
cd vp
cmake --workflow --preset build-secure-boot
```

(Nếu chỉ muốn build mà chưa chạy mô phỏng, dùng `cmake --preset ninja && cmake --build --preset build --target cccd-vp` hoặc `--preset build-secure-boot --target cccd-vp`.)

Khi khởi động, VP mở **2 cổng PTY UART độc lập** rồi **tạm dừng ở dấu nhắc `vp:>> `** (chip giữ ở trạng thái reset, chưa chạy chu kỳ nào):

- **`UART0` (`0x4000_0000`, `/dev/pts/X`)**: chuyên dùng nạp firmware qua giao thức nhị phân UART Bootloader v1 (`sw/tools/flash_uart.py`).
- **`UART1` (`0x4000_B000`, `/dev/pts/Y`)**: chuyên dùng đọc log `boot_rom` và tương tác console với firmware (`miniterm /dev/pts/Y 115200 --raw`). Bạn có thể mở terminal UART1 xuyên suốt quá trình phát triển — **không cần tắt/mở lại mỗi khi nạp firmware mới**.

```text
UART uart0: /dev/pts/X
UART uart1: /dev/pts/Y
Type 'r' + Enter to run, 'h' for help.
vp:>> 
```

**Luồng chạy giống chip thật (ví dụ với Secure Boot):**

1. Khởi chạy VP (`cd vp && cmake --workflow --preset build-secure-boot`) → VP in ra 2 cổng `uart0` (`/dev/pts/X`) và `uart1` (`/dev/pts/Y`), dừng tại `vp:>> `.
2. Mở terminal đọc log & console trên **UART1** (`/dev/pts/Y`): `python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw` (hoặc `screen /dev/pts/Y`).
3. Gõ `r` + Enter tại `vp:>> ` → do Flash đang trống (`0xFFFFFFFF`), `boot_rom` tự vào chế độ chờ nạp, in `[BOOT] Flash empty, waiting on UART0...` và `CCCD_BOOT_READY` trên **UART1**, đồng thời chờ nạp trên **UART0**.
4. Ở terminal khác, nạp firmware qua **UART0** (`/dev/pts/X`): `cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash` → khi xong in `Flash succeed: ... Press 'reset' on VP (or chip) to boot.`, `boot_rom` ghi `[BOOT] Flash programmed. Press 'reset' to boot.` trên **UART1** và dừng chờ reset.
5. Gõ `reset` + Enter tại `vp:>> ` → lần khởi động đầu tiên sau khi nạp, `boot_rom` xác minh chữ ký ECDSA-P256, ghi cờ `VERIFIED` tại `0xF880`, in `SECURE_BOOT_OK` trên **UART1** rồi nhảy vào firmware.
6. Các lần gõ `reset` tiếp theo → `boot_rom` thấy cờ `VERIFIED` tại `0xF880`, bỏ qua bước ECDSA, in `SECURE_BOOT_FAST_OK` trên **UART1** và chạy firmware tức thì!
7. **Nạp lại firmware mới khi firmware cũ đang chạy:** chỉ cần chạy lại lệnh `flash` trên **UART0** (`/dev/pts/X`) — VP tự động phát hiện dữ liệu đến trên `UART0`, ngắt firmware cũ và reset chip vào bootloader (`boot_mode_i=1`) để nhận firmware mới (lệnh `ERASE_PAGE` tự xóa cờ `VERIFIED` cũ). Nạp xong gõ `reset` để xác minh ECDSA lại và chạy firmware mới (hoặc gõ lệnh `boot` tại `vp:>> ` để vào chế độ nạp thủ công).

Các lệnh tại dấu nhắc tương tác `vp:>> ` (không phân biệt hoa/thường):

| Lệnh | Chức năng |
| --- | --- |
| `r`, `run` | Bắt đầu hoặc tiếp tục chạy clock mô phỏng. |
| `p`, `pause` | Tạm dừng clock mô phỏng (CPU về 0%). |
| `reset` | Reset chip khởi động bình thường (`boot_mode_i=0`) như nút RESET trên chip thật, **giữ nguyên `/dev/pts/X` và `/dev/pts/Y`**. |
| `boot` | Reset chip ép vào chế độ nạp UART0 bootloader thủ công (`boot_mode_i=1`), giữ nguyên cả hai PTY. |
| `iso` | Kích hoạt đầu đọc ISO 7816 contact tích hợp (`Iso7816Reader`) để chạy một phiên kiểm thử APDU T=0 mà không cần tắt/build lại VP. |
| `nfc` | Kích hoạt đầu đọc ISO 14443A contactless tích hợp (`Iso14443Reader`) để chạy một phiên kiểm thử RF Layer 2/3/4 (T=CL + APDU) mà không cần tắt/build lại VP. |
| `s`, `status` | Hiển thị trạng thái (`RUNNING` / `PAUSED`), số chu kỳ `cycle`, `rst_ni`, `boot_mode`, cùng trạng thái hai đầu đọc `iso` và `nfc`. |
| `h`, `help` | In danh sách lệnh. |
| `q`, `quit` | Thoát trình mô phỏng (tương đương `Ctrl+C`). |

Các tùy chọn dòng lệnh của `cccd-vp` khi chạy trực tiếp (`./build/cccd-vp` hoặc `./build/secure-boot/cccd-vp`):

- `--run`: chạy mô phỏng ngay lập tức mà không dừng chờ tại `vp:>> ` (phù hợp cho script/chạy không tương tác, vẫn nhận lệnh nếu gõ vào stdin).
- `--iso`: tự kích hoạt đầu đọc ISO 7816 contact (`Iso7816Reader`) và tự thoát với mã `0`/`1` khi phiên kiểm thử hoàn tất (dùng kèm `--run` cho kiểm thử tự động một lần).
- `--nfc`: tự kích hoạt đầu đọc ISO 14443A contactless (`Iso14443Reader`) và tự thoát với mã `0`/`1` khi phiên kiểm thử hoàn tất (dùng kèm `--run`). Khi truyền đồng thời `--iso --nfc` cùng `--run`, VP chạy tuần tự phiên kiểm thử ISO 7816 contact rồi tự động chuyển sang phiên ISO 14443A contactless trên cùng một lần khởi động (phục vụ kiểm thử Dual-Interface).
- `--flash FW.bin`: **tùy chọn**, nạp sẵn vùng flash mô phỏng trước khi nhả reset (`./build/cccd-vp --flash /path/to/fw.bin`). Nếu Flash đã có firmware và `boot_mode_i=0`, Boot ROM sẽ xác minh (nếu bật Secure Boot) và boot thẳng.
- `--uart-log FILE`, `--uart0-log FILE`, `--cycles COUNT`: đổi tệp log console `UART1` (mặc định `uart1.log`), tệp log `UART0` (mặc định `uart0.log`), hoặc giới hạn số chu kỳ chạy.
- Theo dõi toàn bộ log console `UART1` (kể cả khi chưa mở PTY):

```sh
tail -F vp/build/uart1.log
# Hoặc với Secure Boot:
tail -F vp/build/secure-boot/uart1.log
```

Dừng VP bằng lệnh `q` tại `vp:>> ` hoặc `Ctrl+C` ở terminal chạy mô phỏng.

### Bước 2: Build example và nạp firmware qua UART0

Mở terminal thứ hai, vào bất kỳ example nào trong `sw/example/<name>/`, build rồi nạp qua cổng bootloader **`UART0` (`/dev/pts/X`)** mà VP vừa in ra:

```sh
cd sw/example/uart_echo
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Với bản **Secure Boot** (dùng với VP `build-secure-boot`):

```sh
cd sw/example/uart_echo
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

**Chạy trên phần cứng thật (FPGA/board):** dùng cùng lệnh trên, chỉ thay `/dev/pts/X` bằng cổng serial `UART0` thật (ví dụ `/dev/ttyUSB0`):

```sh
cmake -E env CCCD_UART_PORT=/dev/ttyUSB0 cmake --build --preset build --target flash
# Hoặc với Secure Boot:
cmake -E env CCCD_UART_PORT=/dev/ttyUSB0 cmake --build --preset build-secure-boot --target flash
```

Sau khi công cụ báo `Flash succeed`, gõ `reset` + Enter tại dấu nhắc `vp:>> ` để khởi động firmware. Mở (hoặc giữ mở sẵn) terminal nối tiếp tới cổng console **`UART1` (`/dev/pts/Y`)** để xem log boot và tương tác với ứng dụng:

```sh
screen /dev/pts/Y
# Hoặc:
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Image firmware nằm ở `build/sw/<name>.bin` (hoặc `build/secure-boot/sw/<name>.signed.bin` khi bật Secure Boot), kèm tệp `.elf` để tra symbol/địa chỉ.

### Giao thức CCCD UART Bootloader v1

Boot ROM (`vp/boot_rom/boot_rom.c`, `boot_flash.{h,c}`, `boot_uart.{h,c}`, `uart_boot.{h,c}`, xây dựng trên lớp CMSIS tự chứa `vp/boot_rom/arch/` với linker template `rom.ld.in`) không phụ thuộc SDK `sw/` hay HAL. Sau reset, Boot ROM đọc chân phần cứng `BOOT_CTRL->STATUS.BOOT_MODE` (`0x4000_C000`) và kiểm tra word đầu tại `0x2000_0080`:

- Nếu `BOOT_MODE == 1` hoặc Flash trống (`0xFFFFFFFF`), Boot ROM vào chế độ nạp trên `UART0`:
  1. Khởi tạo `flash_ctrl`, bật tạm quyền đọc/ghi/xóa trên region 0 (không khóa `REGWEN`), cấu hình `UART0` ở `115200 8N1` cho khung nhị phân và phát `CCCD_BOOT_READY\r\n` ra **`UART1`**.
  2. Giao tiếp khung nhị phân thuần trên **`UART0`**:
     - **Request (Host → Chip):** magic `"CCCD"` (4 byte) + `cmd` (1 byte) + `reserved[3]` + `addr` (uint32 LE) + `len` (uint32 LE) + `data[0..256]` + IEEE 802.3 `CRC32` (uint32 LE phủ từ `cmd` đến hết `data`).
     - **Response (Chip → Host, 12 byte):** magic `"RSP!"` (4 byte) + `status` (`0x00=OK`, `0x01=ERR_CRC`, `0x02=ERR_PARAM`, `0x03=ERR_FLASH`, `0x04=ERR_CMD`) + `cmd` + `reserved[2]` + `info` (uint32 LE).
     - Các lệnh: `0x01 SYNC` (trả hình học flash `page_size << 16 | num_pages`), `0x02 ERASE_PAGE`, `0x03 WRITE_CHUNK` (4–256 byte, căn 4 byte), `0x04 BOOT`.
  3. Công cụ host `sw/tools/flash_uart.py` (chỉ dùng Python 3 stdlib, không cần `pyserial`) tự động bỏ qua các trang 2 KiB và các chunk 256 byte chứa toàn `0xFF`, tự thử lại khi gặp `ERR_CRC`/timeout, rồi gửi `BOOT`.
  4. Khi nhận `BOOT`, Boot ROM tắt quyền ghi/xóa region 0, gửi `RSP! OK` trên `UART0`, dọn sạch `UART0`, in `[BOOT] Flash programmed. Press 'reset' to boot.\r\n` trên **`UART1`** rồi dừng chờ người dùng nhấn `reset`.
- Nếu `BOOT_MODE == 0` và Flash có firmware, Boot ROM chạy `secure_boot_verify()` (khi `CCCD_SECURE_BOOT=ON`), bật `FLASH_CTRL_EXEC`, thực thi `fence.i` và nhảy tới `0x20000080`.

## Bản đồ bộ nhớ khi boot

| Vùng | Địa chỉ | Dung lượng |
| --- | --- | --- |
| Boot ROM | `0x00040000` | 16 KiB |
| SRAM | `0x10000000` | 16 KiB |
| Flash dữ liệu | `0x20000000` | 64 KiB, hai bank 32 KiB |
| Thanh ghi `UART0` (Bootloader) | `0x40000000` | 4 KiB |
| Thanh ghi `flash_ctrl` | `0x40008000` | 512 byte |
| Thanh ghi ISO 7816 contact | `0x40009000` | 4 KiB |
| Thanh ghi Montgomery (`modexp` + `Mul256`) | `0x4000A000` | 4 KiB |
| Thanh ghi `UART1` (Console / App) | `0x4000B000` | 4 KiB |
| Thanh ghi `BOOT_CTRL` (`boot_mode_i`) | `0x4000C000` | 256 byte |
| Thanh ghi ISO 14443A contactless | `0x4000D000` | 4 KiB |
| Thanh ghi OTBN | `0x40010000` | 64 KiB |

Khi bắt đầu mô phỏng, vùng Boot ROM chứa mã đã build từ `vp/boot_rom/` và nhúng sẵn vào `cccd-vp`. Vùng flash khởi đầu trống (`0xff`) trừ khi truyền `--flash`. Ibex bắt đầu tại `0x00040080`, chạy `flash_ctrl` init; nếu `BOOT_CTRL.STATUS[0] == 1` hoặc Flash trống thì mở UART Bootloader v1 trên `UART0` (báo sẵn sàng trên `UART1`) rồi dừng chờ `reset`; nếu `BOOT_CTRL.STATUS[0] == 0` và Flash có mã thì xác minh chữ ký (nếu bật Secure Boot), bật `EXEC`, chạy `fence.i` và nhảy sang `0x20000080`. Startup của firmware cài vector ngắt, chép `.data` từ flash vào SRAM, xóa `.bss` rồi gọi `main`.

Trong VP, `prim_flash` mô phỏng bộ nhớ vật lý. Thao tác đọc, ghi chương trình và xóa của CPU đi qua controller. Scrambling bị tắt và đầu nối OTP dùng đáp ứng mô phỏng.

## Terminal UART

Chạy VP ở terminal thứ nhất (`cd vp && cmake --workflow --preset build`, gõ `r` tại `vp:>> `). Ở terminal thứ hai, build và nạp `uart_terminal` qua **`UART0` (`/dev/pts/X`)** rồi gõ `reset` tại `vp:>> `:

```sh
cd sw/example/uart_terminal
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào cổng console **`UART1` (`/dev/pts/Y`)** (hoặc cổng console trên phần cứng thật) bằng `miniterm`:

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Tại dấu nhắc `cccd>`, gõ `help`, `echo Xin chao`, `clear` hoặc `info` rồi nhấn Enter. Dùng Backspace để sửa dòng và `Ctrl+]` để thoát `miniterm`. Firmware nằm trong `sw/example/uart_terminal/build/sw/`, còn log console UART1 của VP nằm trong `vp/build/uart1.log`.

## Kiểm tra

### 1. Chạy toàn bộ bộ kiểm thử hồi quy tự động (`vp/tests/run_all.py`)

Từ thư mục gốc repo (sau `source opentitan_env.sh` nếu dùng bản cài Verilator cục bộ):

```sh
python3 vp/tests/run_all.py
```

`vp/tests/run_all.py` tự động thực hiện trọn bộ kiểm thử:

1. Kiểm tra đồng bộ cấu hình SoC (`python3 soc/sync_soc_config.py --check`).
2. Tự build `cccd-vp` (cả bản thường lẫn `build-secure-boot`) và các firmware mẫu còn thiếu qua CMake presets (dùng `--no-build` để chạy lại ngay trên binary đã build sẵn, hoặc `--rebuild` để ép build lại).
3. Chạy lần lượt toàn bộ kịch bản kiểm thử và báo `PASS`/`FAIL` cho từng bài:
   - **Normal**: `iso14443` (kèm kiểm tra FDT chuẩn 1172/1236 chu kỳ), `dual_interface` (`--iso --nfc`), `iso7816_contact`, `uart_echo`, `sha256`, `montgomery`.
   - **Secure Boot** (xác minh `SECURE_BOOT_OK`): `iso14443`, `dual_interface`, `iso7816_contact`.

Có thể chạy lẻ từng script trong `vp/tests/` (dùng chung harness `vp/tests/vp_harness.py`; mặc định tự tìm binary ở thư mục build chuẩn, hoặc truyền `--secure-boot`, `--vp`, `--firmware`, hay 2 tham số vị trí `<cccd-vp> <fw.bin>`):

```sh
python3 vp/tests/uart_echo.py
python3 vp/tests/sha256.py
python3 vp/tests/montgomery.py
python3 vp/tests/iso7816_contact.py
python3 vp/tests/iso14443.py
python3 vp/tests/dual_interface.py
python3 vp/tests/iso14443.py --secure-boot
```

### 2. Kiểm tra thủ công từng thành phần (VP, firmware và nạp UART0)

Do `vp/` và `sw/example/*` tách độc lập 100%, có thể kiểm tra riêng từng lớp:

1. **Kiểm tra đồng bộ bản đồ bộ nhớ SoC**:

```sh
python3 soc/sync_soc_config.py --check
```

2. **Build kiểm tra VP và Boot ROM** (chỉ build không chạy mô phỏng, cả cấu hình thường và Secure Boot):

```sh
cd vp
cmake --preset ninja && cmake --build --preset build --target cccd-vp
cmake --preset ninja-secure-boot && cmake --build --preset build-secure-boot --target cccd-vp
```

3. **Build kiểm tra các example** (cả `build` và `build-secure-boot`, không cần Verilator):

```sh
cd sw/example/uart_echo
cmake --workflow --preset build
cmake --workflow --preset build-secure-boot
```

4. **Kiểm tra nạp UART0 và chạy trên VP / phần cứng thật**:
   - Chạy VP (`cd vp && cmake --workflow --preset build` hoặc `build-secure-boot`), mở `miniterm /dev/pts/Y 115200 --raw` (UART1), gõ `r` + Enter tại `vp:>> `, rồi nạp qua UART0 bằng `cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash` (hoặc `build-secure-boot`) và gõ `reset` tại `vp:>> `.
   - Quan sát đầu ra trong `vp/build/uart1.log` (hoặc `vp/build/secure-boot/uart1.log`) và tương tác qua `miniterm` / `screen` trên `/dev/pts/Y`.
   - Với Secure Boot, kiểm tra chuỗi `SECURE_BOOT_OK` lần boot đầu, `SECURE_BOOT_FAST_OK` ở các lần `reset` tiếp theo, và thử nạp image bị sửa đổi qua UART0 để xác nhận `SECURE_BOOT_FAIL` (xem mục **Secure boot** bên dưới).

## Terminal AES-128 trên VP

Example `aes` mã hóa AES-128 ECB bằng khối AES OpenTitan. Firmware gọi HAL khởi tạo `entropy_src → CSRNG → EDN`, gọi `HAL_AES_Init()` với khóa minh họa `000102030405060708090a0b0c0d0e0f`, rồi gọi `HAL_AES_ProcessBlock()` cho từng block. Driver nạp dữ liệu qua MMIO và đọc ciphertext từ `DATA_OUT_0..3`.

Để VP theo dõi datapath AES trong RTL và in bảng state sau `AddRoundKey` (vòng 0 là phép XOR khóa ban đầu, vòng 10 là đầu ra cuối của cipher core) vào cùng terminal và log UART, bật tùy chọn `-DCCCD_AES_ROUND_TRACE=ON` khi build `vp/`:

```sh
cd vp
cmake --preset ninja -DCCCD_AES_ROUND_TRACE=ON
cmake --build --preset build
```

(Lệnh `cmake --build --preset build` sẽ build và mở thẳng `vp:>> `; gõ `r` + Enter để chạy.)

Ở terminal thứ hai, build và nạp example `aes`:

```sh
cd sw/example/aes
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối tới cổng console **`UART1` (`/dev/pts/Y`)** (sau khi nạp xong qua UART0 và gõ `reset` tại `vp:>> `):

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Tại dấu nhắc `aes>`, nhập văn bản hoặc dùng `hex:` theo sau là các cặp chữ số hex, rồi nhấn Enter. Giới hạn là 256 byte dữ liệu mỗi dòng. Firmware chia dữ liệu thành các block 16 byte và thêm byte `00` nếu block cuối còn thiếu. Với đầu vào 35 byte (khi VP bật `CCCD_AES_ROUND_TRACE=ON`), VP in ba bảng, bắt đầu bằng `Block 1/3`, rồi in một dòng `Ciphertext` chứa kết quả ghép theo thứ tự block.

Thử `hex:00112233445566778899aabbccddeeff` để kiểm tra một block. Ciphertext của vector này là `69c4e0d86a7b0430d8cdb78070b4c55a`. Dùng `tail -F vp/build/uart1.log` để theo dõi cùng kết quả.

## Khối AES phần cứng

AES của OpenTitan nối vào bus TL-UL tại `0x40001000–0x400010ff`. Firmware lấy địa chỉ cơ sở từ `CCCD_AES_BASE` hoặc con trỏ ngoại vi `AES` trong `cccd.h`. Header `sw/arch/include/regs/cccd_aes_regs.h` định nghĩa cấu trúc CMSIS `AES_TypeDef` (`__IO`/`__I`/`__O`) cùng offset và các trường bit của thanh ghi. Dùng truy cập MMIO 32 bit.

| Thanh ghi | Offset từ `CCCD_AES_BASE` |
| --- | --- |
| `ALERT_TEST` | `0x00` |
| `KEY_SHARE0_0` đến `KEY_SHARE0_7` | `0x04`–`0x20` |
| `KEY_SHARE1_0` đến `KEY_SHARE1_7` | `0x24`–`0x40` |
| `IV_0` đến `IV_3` | `0x44`–`0x50` |
| `DATA_IN_0` đến `DATA_IN_3` | `0x54`–`0x60` |
| `DATA_OUT_0` đến `DATA_OUT_3` | `0x64`–`0x70` |
| `CTRL_SHADOWED` | `0x74` |
| `CTRL_AUX_SHADOWED` | `0x78` |
| `CTRL_AUX_REGWEN` | `0x7c` |
| `TRIGGER` | `0x80` |
| `STATUS` | `0x84` |
| `CTRL_GCM_SHADOWED` | `0x88` |

Ví dụ đọc trạng thái trong firmware:

```c
#include "cccd.h"

static uint32_t aes_status(void) {
  return AES->STATUS;
}
```

Chờ `STATUS.IDLE` trước khi cấu hình và ghi cùng một giá trị hai lần vào `CTRL_SHADOWED`. Ghi đủ tám word cho mỗi nhóm `KEY_SHARE0` và `KEY_SHARE1`. XOR hai nhóm cho ra khóa. Chờ `STATUS.INPUT_READY` rồi ghi bốn word dữ liệu vào theo thứ tự little-endian. Ở chế độ tự động, AES bắt đầu sau khi nhận đủ bốn word. Chờ `STATUS.OUTPUT_VALID` trước khi đọc cả bốn word kết quả.

AES nhận entropy từ EDN. Firmware cần khởi tạo chuỗi entropy_src, CSRNG và EDN trước khi yêu cầu AES reseed PRNG. Khóa được nạp qua MMIO, còn giao diện nạp khóa từ key manager được để ở trạng thái không có khóa hợp lệ.

## KMAC và hệ thống entropy

Các khối được nối vào cùng bus TL-UL và dùng chung clock/reset của SoC. Bản đồ địa chỉ được quản lý tập trung tại `soc/soc_config.json` và đồng bộ/kiểm tra qua `soc/sync_soc_config.py` sang `hw/rtl/cccd_soc_pkg.sv` (RTL), `sw/arch/include/cccd_memmap.h` (SDK firmware, include sẵn qua `cccd.h`) và `vp/boot_rom/arch/include/cccd_memmap.h` (Boot ROM độc lập).

| Khối | Địa chỉ cơ sở | Kích thước | Macro trong `cccd.h` | Header thanh ghi |
| --- | --- | --- | --- | --- |
| KMAC/SHA-3 | `0x40004000` | `0x1000` | `CCCD_KMAC_BASE` / `KMAC` | `sw/arch/include/regs/cccd_kmac_regs.h` |
| Entropy source | `0x40005000` | `0x100` | `CCCD_ENTROPY_SRC_BASE` / `ENTROPY_SRC` | `sw/arch/include/regs/cccd_entropy_src_regs.h` |
| CSRNG | `0x40006000` | `0x100` | `CCCD_CSRNG_BASE` / `CSRNG` | `sw/arch/include/regs/cccd_csrng_regs.h` |
| EDN | `0x40007000` | `0x80` | `CCCD_EDN_BASE` / `EDN` | `sw/arch/include/regs/cccd_edn_regs.h` |

KMAC có cửa sổ `STATE` ở offset `0x400` và `MSG_FIFO` ở offset `0x800`. Cấu hình mặc định bật đầy đủ KMAC và masking. Hai phần của state nằm cách nhau `0x100` byte, cần XOR hai phần để thu được digest. Firmware có thể dùng KMAC, SHA-3, SHAKE và cSHAKE qua giao diện thanh ghi. Các giao diện ứng dụng phần cứng và sideload key được giữ ở trạng thái không có yêu cầu/khóa hợp lệ.

Các khối truyền entropy theo sơ đồ dưới đây.

```text
Nguồn nhiễu giả lập của VP
           ↓
      entropy_src
           ↓
         CSRNG ── giao diện phần mềm qua MMIO
           ↓ ứng dụng phần cứng số 0
          EDN
           ├── endpoint 0 → AES
           └── endpoint 1 → KMAC
```

Firmware khởi tạo theo thứ tự dưới đây.

1. Cấu hình health tests và conditioner của `entropy_src`, rồi bật `MODULE_ENABLE`.
2. Bật CSRNG qua `CTRL`. Nếu muốn đọc dữ liệu sinh ra qua MMIO, bật thêm `SW_APP_ENABLE` và gửi các lệnh instantiate/generate qua `CMD_REQ`.
3. Cấu hình EDN ở chế độ boot, software hoặc auto request rồi bật EDN. Trong auto mode, lập trình `RESEED_CMD`, `GENERATE_CMD`, `MAX_NUM_REQS_BETWEEN_RESEEDS` và gửi instantiate qua `SW_CMD_REQ`.
4. Với KMAC, ghi hai lần `ENTROPY_CFG_SHADOWED` để chọn EDN mode và tắt entropy boot mode. Chờ `STATUS.ENTROPY_READY` trước khi chạy KMAC dùng khóa. AES có thể yêu cầu reseed qua `TRIGGER.PRNG_RESEED`.

Các trường enable kiểu MuBi4 dùng `0x6` cho true và `0x9` cho false. Các bit và trường cụ thể có macro trong các header tương ứng. Firmware hiện truy cập các khối bằng polling các thanh ghi trạng thái.

VP tạo các mẫu giả ngẫu nhiên 4 bit tại đầu vào RNG của `entropy_src`, còn health tests, conditioner, CSRNG và EDN chạy RTL đầy đủ. Mô hình đầu vào này phục vụ mô phỏng chức năng. Khi kết nối nguồn nhiễu thực, dùng các cổng `entropy_rng_enable_o`, `entropy_rng_valid_i` và `entropy_rng_bits_i` của `cccd_top`.

## Ví dụ SHA-256

Example `sha256` nhận một dòng văn bản qua UART rồi gọi `HAL_HMAC_Hash()` ở chế độ SHA-256. Driver dùng cấu trúc CMSIS `HMAC_TypeDef` trong `sw/arch/include/regs/cccd_hmac_regs.h` để điều khiển khối HMAC tại `0x40002000`.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `sha256`:

```sh
cd sw/example/sha256
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối tới cổng console **`UART1` (`/dev/pts/Y`)** sau khi nạp xong và gõ `reset` tại `vp:>> `:

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Nhập chuỗi tại dấu nhắc `sha256>` rồi nhấn Enter. Nhấn Backspace để sửa văn bản, hoặc Enter trên dòng rỗng để băm chuỗi rỗng. Mỗi dòng tối đa 1024 byte, gồm cả byte UTF-8. Firmware giữ nguyên dấu cách và bỏ ký tự kết thúc dòng khỏi dữ liệu băm. Dòng vượt giới hạn sẽ được báo lỗi để nhập lại.

```text
sha256> abc
SHA-256 = ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
sha256>
```

Đối chiếu kết quả trên máy tính bằng `python3 -c 'import hashlib; print(hashlib.sha256(input().encode("utf-8")).hexdigest())'` rồi nhập cùng chuỗi. Thoát `miniterm` bằng `Ctrl+]`. Log đầy đủ nằm tại `vp/build/uart1.log`.

## Ví dụ KMAC128

Example `kmac` tính tag KMAC128 dài 32 byte bằng khối KMAC OpenTitan. Firmware dùng các driver HAL để khởi tạo `entropy_src → CSRNG → EDN → KMAC`, rồi chạy vector số 1 trong bộ ví dụ của NIST. Sau khi in `NIST KMAC128 self-test PASS`, firmware nhận từng dòng văn bản qua UART và in tag dạng hex. [Vector kiểm thử KMAC của NIST](https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Standards-and-Guidelines/documents/examples/KMAC_samples.pdf)

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `kmac`:

```sh
cd sw/example/kmac
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào cổng console **`UART1` (`/dev/pts/Y`)**:

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Tại `kmac>`, nhập tối đa 256 byte văn bản rồi nhấn Enter. Example dùng khóa minh họa công khai gồm các byte từ `40` đến `5f` và chuỗi tùy biến rỗng. Thử nhập `abc`, rồi `abd` để xem tag thay đổi. Mỗi tag cũng xuất hiện trong `vp/build/uart1.log`.

```text
kmac> abc
KMAC128 = 8d86ee7dad69c94a1413222da3d1a9dcfb9757ccd5b6f4aa81086c9cc6305b0e
```

## Ví dụ entropy_src

Example `entropy_src` đọc seed trực tiếp từ phần cứng qua MMIO. Firmware đặt `RouteToSoftware = true` khi gọi `HAL_ENTROPY_SRC_Init()`. Mỗi lần đọc, `HAL_ENTROPY_SRC_ReadSeed()` đợi `INTR_STATE.ES_ENTROPY_VALID`, đọc 12 word từ cùng thanh ghi `ENTROPY_DATA` rồi xóa cờ báo dữ liệu.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `entropy_src`:

```sh
cd sw/example/entropy_src
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào cổng console **`UART1` (`/dev/pts/Y`)**:

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Firmware tự in một dòng `Seed (384 bits)` lúc khởi động. Mỗi lần nhấn Enter tại `entropy>`, firmware đọc seed kế tiếp và in 12 word 32 bit theo thứ tự đọc thanh ghi. Log nằm trong `vp/build/uart1.log`. Trong VP, RTL `entropy_src` xử lý các mẫu giả ngẫu nhiên do nguồn mô phỏng cung cấp.

## Ví dụ CSRNG

Example `csrng` sinh số giả ngẫu nhiên bằng CSRNG của OpenTitan. Khi khởi động, firmware cấu hình `ENTROPY_SRC` cấp seed 384 bit cho CSRNG qua phần cứng (`RouteToSoftware = false`). Firmware bật giao diện lệnh cho CPU (`EnableSoftwareApp = true`), gọi `HAL_CSRNG_Instantiate()` để khởi tạo trạng thái từ seed, rồi gọi `HAL_CSRNG_Generate()` để in block 128 bit đầu tiên.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `csrng`:

```sh
cd sw/example/csrng
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào cổng console **`UART1` (`/dev/pts/Y`)**:

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Nhấn **Enter** tại `csrng>` để sinh block tiếp theo từ trạng thái hiện tại. Dòng `Random (128 bits)` gồm bốn word 32 bit theo thứ tự CPU đọc thanh ghi `GENBITS`. Nhấn riêng phím **r** để gọi `HAL_CSRNG_Reseed()`. Khi thấy `Reseeded from ENTROPY_SRC.`, nhấn **Enter** để sinh block từ trạng thái vừa cập nhật. Có thể xem lại toàn bộ đầu ra ở `vp/build/uart1.log`.

## Ví dụ ISO 7816 contact

Example `iso7816_contact` mô phỏng CCCD ở vai trò thẻ T=0. Đầu đọc `Iso7816Reader` được **tích hợp sẵn trong `cccd-vp`** (không cần build lại VP với cờ riêng): khi kích hoạt bằng lệnh `iso`, đầu đọc cấp clock 3,6864 MHz và điều khiển `RST`, rồi trao đổi từng bit trên đường `I/O` bán song công. IP phía thẻ phát ATR `3B 00` tự động, còn firmware dùng HAL MMIO và lớp T=0 để xử lý `SELECT AID` cho AID demo `F0 43 43 43 44 01` và lệnh đọc phiên bản `80 CA 00 00 01`.

1. Chạy VP bình thường (`cd vp && cmake --workflow --preset build`, hoặc `build-secure-boot` với Secure Boot), mở `miniterm /dev/pts/Y 115200 --raw` (UART1), rồi gõ `r` + Enter tại `vp:>> `.
2. Ở terminal thứ hai, build và nạp `iso7816_contact` qua `UART0` (`/dev/pts/X`):

```sh
cd sw/example/iso7816_contact
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

(Hoặc với Secure Boot:)

```sh
cd sw/example/iso7816_contact
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

3. Gõ `reset` + Enter tại `vp:>> ` — trên `UART1` sẽ hiện `SECURE_BOOT_OK` (nếu bật Secure Boot) và dòng:

```text
ISO 7816 contact card ready.
Type 'iso' in VP console (vp:>>) to start reader test.
```

4. Gõ `iso` + Enter tại `vp:>> ` để chạy phiên kiểm thử 6 bước APDU (kiểm tra thời điểm bắt đầu ATR, parity, mã trạng thái khi chưa chọn ứng dụng hoặc gửi sai độ dài, chọn AID và đọc phiên bản). Khi đạt, terminal VP in `ISO7816 PASS` rồi tự ngắt kết nối thẻ và quay lại `vp:>> ` — bạn có thể gõ `iso` lại nhiều lần, `reset`, hoặc nạp firmware khác ngay trên cùng phiên VP.

(Để chạy tự động một lần và tự thoát với mã 0/1: `./build/cccd-vp --iso --run --flash sw/example/iso7816_contact/build/sw/iso7816_contact.bin`.)

IP phát ATR tự động. FIFO nhận giữ header T=0 đầu tiên trong lúc ROM nạp và xác minh firmware. Software đọc/ghi qua ba thanh ghi 32 bit.

| Offset | Thanh ghi | Nội dung |
| --- | --- | --- |
| `0x00` | `STATUS` | Bit 0 phiên hoạt động, bit 1 ATR hoàn tất, bit 2 RX có dữ liệu, bit 3 TX có chỗ, bit 4 RX tràn. |
| `0x04` | `RXDATA` | Đọc và lấy một byte khỏi FIFO. Bit 31 dữ liệu hợp lệ, bit 8 lỗi parity hoặc framing, bit 7–0 là byte nhận. |
| `0x08` | `TXDATA` | Ghi byte cần phát vào bit 7–0. |

Bản demo dùng direct convention, 372 chu kỳ clock đầu đọc mỗi ETU và polling. Khi gặp lỗi ký tự, firmware chờ đầu đọc reset phiên. Phạm vi còn lại của chuẩn gồm PPS, T=1, cơ chế truyền lại ký tự và lớp điện của tiếp điểm vật lý.

## ISO 14443A contactless và Dual-Interface

SoC tích hợp ngoại vi thẻ thông minh không tiếp xúc ISO/IEC 14443A (`hw/rtl/cccd_iso14443.sv`, tốc độ 106 kbps, tần số sóng mang 13,56 MHz) song song với khối ISO 7816 contact để hỗ trợ hoàn chỉnh mô hình **Dual-Interface CCCD**.

### Kiến trúc ISO 14443A (Layer 2/3 phần cứng + Layer 4 T=CL)

- **Ranh giới AFE–Digital trên `cccd_top` (`hw/rtl/cccd_top.sv`)**: tách biệt sạch khỏi mạch tương tự (analog front-end) qua 4 tín hiệu số: `rf_clk_i` (đồng hồ sóng mang 13,56 MHz phục hồi từ AFE), `rf_field_i` (phát hiện trường RF), `rf_rx_i` (tín hiệu giải điều chế 100% ASK từ đầu đọc PCD) và `rf_tx_o` (tín hiệu điều chế tải sóng mang phụ từ thẻ PICC). Bus TL-UL (`clk_i`, 7,3728 MHz) và miền RF (`rf_clk_i`) được cách ly CDC bằng `prim_flop_2sync`, `prim_sync_reqack_data` và hai FIFO bất đồng bộ `prim_fifo_async`.
- **Layer 2 PHY phần cứng (`hw/rtl/cccd_iso14443_phy.sv`)**: giải mã Modified Miller 100% ASK (hỗ trợ khung ngắn 7 bit, khung chuẩn 8 bit + parity lẻ + kiểm tra `CRC_A`, và khung anticollision cắt giữa byte), mã hóa Manchester trên sóng mang phụ 847,5 kHz ($f_c/16$), tự động tính/gắn `CRC_A` (ISO/IEC 13239: giá trị khởi đầu `0x6363`, đa thức phản chiếu `0x8408`) và căn lưới thời gian **FDT (Frame Delay Time)** chính xác theo chu kỳ `rf_clk_i`.
- **Layer 3 Anticollision phần cứng (`hw/rtl/cccd_iso14443_anticoll.sv`)**: FSM phần cứng tự động xử lý `REQA`/`WUPA` → `ATQA`, chống đụng độ CL1/CL2 theo bit và theo byte (`NVB` đầy đủ hoặc từng phần), `SELECT` CL1/CL2 → `SAK` cho cả **UID 4 byte** (single-cascade) và **UID 7 byte** (double-cascade với cascade tag `0x88`), lệnh `HLTA`, rồi chuyển tiếp khung Layer 4 lên firmware ở trạng thái `ACTIVE`.
- **Layer 4 T=CL và tầng APDU dùng chung (firmware)**: driver HAL (`sw/drivers/hal/include/cccd_hal_iso14443.h`) và middleware T=CL không chặn (`sw/middleware/include/cccd_iso14443_tcl.h`) xử lý `RATS`/`ATS` (`FSCI=2`, `FSC=32`, historical bytes `"CCCD"`), `PPS`, `I-Block` có chaining RX/TX, `R(ACK)`/`R(NAK)` (truyền lại khi lỗi), `S(WTX)` và `S(DESELECT)`. Tầng ứng dụng `cccd_apdu` (`sw/middleware/include/cccd_apdu.h`) dùng chung cho cả ISO 7816 T=0 lẫn ISO 14443A T=CL (hỗ trợ `SELECT AID` `F0 43 43 43 44 01`, đọc phiên bản `80 CA 00 00 01`, `GET CHALLENGE` `00 84` từ `CSRNG`, `ECHO_CHAIN` `80 E0`, `WTX_TEST` `80 F0` và chuyển chế độ UID 4B/7B `80 F2`).

Thanh ghi ngoại vi nằm tại `0x4000_D000` (`CCCD_ISO14443_BASE` / `ISO14443`, định nghĩa trong `sw/arch/include/regs/cccd_iso14443_regs.h`):

| Offset | Thanh ghi | Truy cập | Nội dung |
| --- | --- | --- | --- |
| `0x000` | `CTRL` | R/W | Bit 0 `ENABLE`, bit 1 `AUTO_ANTICOLL`, bit 2 `AUTO_CRC_TX`, bit 3 `UID_7BYTE`; xung W1P: bit 4 `GO_HALT`, bit 5 `CLEAR_RX`, bit 6 `CLEAR_TX`. |
| `0x004` | `STATUS` | R | Bit 0 `FIELD_ON`, bit 3–1 `STATE` (`0=POWER_OFF`, `1=IDLE`, `2=READY1`, `3=READY2`, `4=ACTIVE`, `5=HALT`, `6=READY1*`, `7=READY2*`), bit 4 `RX_FRAME_READY`, bit 5 `RX_CRC_OK`, bit 6 `RX_PARITY_ERR`, bit 7 `RX_OVERRUN`, bit 8 `TX_BUSY`, bit 9 `TX_READY`, bit 10 `RX_VALID`, bit 11 `ACTIVE`. |
| `0x008` | `ATQA` | R/W | Giá trị `ATQA` 16 bit (mặc định `0x0004` cho UID 4B, `0x0044` cho UID 7B). |
| `0x00C` | `SAK` | R/W | Byte `SAK` cuối 8 bit (mặc định `0x20`, báo hỗ trợ ISO 14443-4). |
| `0x010` | `UID0` | R/W | 4 byte đầu của UID (`UID[0..3]`, LSB là byte 0). |
| `0x014` | `UID1` | R/W | 3 byte tiếp theo của UID (`UID[4..6]` tại bit 23–0 khi bật `UID_7BYTE`). |
| `0x018` | `RX_INFO` | R | Bit 15–0 độ dài byte khung nhận (`LEN`), bit 23–16 số bit dư cuối (`LAST_BITS`). |
| `0x01C` | `RX_DATA` | R | Lấy một byte từ RX FIFO: bit 31 `VALID`, bit 7–0 là byte dữ liệu. |
| `0x020` | `TX_DATA` | W | Đẩy một byte cần phát vào TX FIFO (bit 7–0). |
| `0x024` | `TX_CMD` | W | Bit 0 `START` phát khung từ TX FIFO, bit 1 `HALT_AFTER_TX` tự về `HALT` sau khi phát, bit 15–8 `FDT_MIN_N`. |
| `0x028` | `FDT_CYCLES` | R | Số chu kỳ `rf_clk_i` trôi qua kể từ EOF của khung RX gần nhất. |

### Build và kiểm thử `iso14443_contactless` và `dual_interface`

Đầu đọc ISO 14443A (`Iso14443Reader`) được **tích hợp sẵn trong `cccd-vp`** cùng với `Iso7816Reader`.

#### 1. Chạy tương tác trên VP (`vp:>> nfc` và `vp:>> iso`)

Khởi chạy VP ở terminal thứ nhất (`cd vp && cmake --workflow --preset build`, hoặc `build-secure-boot` với Secure Boot), mở `miniterm /dev/pts/Y 115200 --raw` (`UART1`), gõ `r` + Enter tại `vp:>> `. Ở terminal thứ hai, build và nạp một trong hai firmware qua `UART0` (`/dev/pts/X`):

- **Contactless thuần (`sw/example/iso14443_contactless`)**:

```sh
cd sw/example/iso14443_contactless
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash

# Hoặc với Secure Boot:
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

Sau khi gõ `reset` tại `vp:>> `, `UART1` in:

```text
ISO 14443A contactless card ready.
Type 'nfc' in VP console (vp:>>) to start reader test.
```

Gõ `nfc` + Enter tại `vp:>> ` để chạy trọn bộ kịch bản kiểm thử RF (REQA/ATQA, anticollision CL1 `NVB=0x25` và `0x20`, SELECT CL1, RATS/ATS, PPS, SELECT AID, bỏ qua khung sai CRC, `R(NAK)` retry, `GET CHALLENGE` từ CSRNG, `ECHO_CHAIN` 64 byte, `WTX`, chuyển sang UID 7B → `S(DESELECT)` → HALT → `WUPA` → CL1/CL2 SELECT → `HLTA`). Khi đạt, VP in `ISO14443 PASS` và quay lại dấu nhắc `vp:>> `.

- **Dual-Interface (`sw/example/dual_interface`)**:

```sh
cd sw/example/dual_interface
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash

# Hoặc với Secure Boot:
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

Sau khi gõ `reset` tại `vp:>> `, `UART1` in:

```text
Dual-interface CCCD ready (ISO 7816 contact + ISO 14443A contactless).
Type 'iso' or 'nfc' in VP console (vp:>>).
```

Firmware chạy vòng lặp polling không chặn đồng thời cả hai ngoại vi `ISO7816` và `ISO14443` với ngữ cảnh phiên độc lập cho từng giao diện. Tại `vp:>> `, bạn có thể gõ `iso` để kiểm thử contact (`ISO7816 PASS`) và gõ `nfc` để kiểm thử contactless (`ISO14443 PASS`) trên cùng một phiên VP.

#### 2. Kiểm thử tự động (CLI và script hồi quy Python)

Sau khi đã build `cccd-vp` và các firmware ở bước trên, có thể chạy kiểm thử một lệnh tự động (từ thư mục gốc repo):

```sh
# Chạy trực tiếp cccd-vp (tự thoát với mã 0/1)
./vp/build/cccd-vp --run --nfc \
  --flash sw/example/iso14443_contactless/build/sw/iso14443_contactless.bin
./vp/build/cccd-vp --run --iso --nfc \
  --flash sw/example/dual_interface/build/sw/dual_interface.bin

# Chạy toàn bộ bộ hồi quy (normal + secure-boot)
python3 vp/tests/run_all.py

# Script hồi quy tự động (hỗ trợ chạy không tham số, --secure-boot, hoặc <cccd-vp> <fw.bin>)
python3 vp/tests/iso14443.py vp/build/cccd-vp \
  sw/example/iso14443_contactless/build/sw/iso14443_contactless.bin
python3 vp/tests/dual_interface.py vp/build/cccd-vp \
  sw/example/dual_interface/build/sw/dual_interface.bin
python3 vp/tests/iso7816_contact.py vp/build/cccd-vp \
  sw/example/iso7816_contact/build/sw/iso7816_contact.bin

# Kiểm thử tự động với Secure Boot (VP build-secure-boot + firmware .signed.bin)
python3 vp/tests/iso14443.py --secure-boot
python3 vp/tests/dual_interface.py --secure-boot
python3 vp/tests/iso7816_contact.py --secure-boot
```

## Ví dụ flash_ctrl

Example `flash_ctrl` chạy firmware từ bank 0 và dùng trang cuối của bank 1 tại `0x2000f800` để thử xóa, ghi bốn word, đọc lại và so sánh. Lệnh ghi đi qua hai cửa sổ ghi 64 byte. Sau đó example xóa lại trang và kiểm tra các word đã ghi trở về `0xffffffff`. UART in `Flash demo PASS` khi toàn bộ thao tác thành công.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`, dùng bản không bật Secure Boot vì Secure Boot khóa ghi/xóa flash). Ở terminal thứ hai, build và nạp `flash_ctrl`:

```sh
cd sw/example/flash_ctrl
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối tới cổng console **`UART1` (`/dev/pts/Y`)**:

```sh
python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw
```

Tại dấu nhắc `flash>`, nhấn Enter để chạy demo. Kết quả xuất hiện ngay trong terminal và có thể nhấn Enter lần nữa để chạy lại. Log UART1 nằm ở `vp/build/uart1.log`.

## Secure boot

Khi bật `CCCD_SECURE_BOOT=ON` ở `vp/`, Boot ROM (`vp/boot_rom/boot_rom.c`, `boot_flash.{h,c}`, `boot_uart.{h,c}`, `uart_boot.{h,c}`, `boot_ecdsa_p256.{h,c}` và `secure_boot.{h,c}`) chạy chu trình **Fast Verified Boot (ECDSA-P256)** mỗi lần khởi động bình thường (`reset` với `BOOT_MODE == 0`), toàn bộ log trạng thái in ra **`UART1`**:

1. Kiểm tra manifest tại `0x2000f800` (magic `"CCCD"`, phiên bản `1`, điểm vào `0x80`, kích thước căn 4 byte và không tràn sang trang manifest).
2. Kiểm tra cờ **`VERIFIED`** gồm 2 word (`"VERI"`, `"FIED"`) tại offset `0xF880` (căn 64 byte trong trang manifest):
   - **Đường khởi động nhanh (`SECURE_BOOT_FAST_OK`)**: nếu cờ đã được ghi từ lần xác minh trước, Boot ROM bỏ qua SHA-256 và ECDSA, gọi ngay `lock_flash()` + thiết lập PMP khóa cứng, in `SECURE_BOOT_FAST_OK\r\n` trên `UART1` rồi nhảy tức thì sang `0x20000080`.
   - **Lần khởi động đầu sau khi nạp (`SECURE_BOOT_OK`)**: do `ERASE_PAGE(0xF800)` lúc nạp firmware mới đã xóa `0xF880` về `0xFFFFFFFF`, Boot ROM in `[BOOT] Verifying ECDSA-P256...\r\n` trên `UART1` và thực hiện xác minh đầy đủ:
     1. Tính SHA-256 phủ firmware và 16 byte header manifest bằng khối **HMAC** (`CCCD_HMAC_BASE`).
     2. Khởi tạo **`entropy_src → CSRNG`** (chế độ FIPS) sinh 12 word ngẫu nhiên cho **ngẫu nhiên hóa tọa độ Jacobian** ($\lambda, \lambda^2, \lambda^3$) và **random jitter** chống phân tích kênh kề, rồi `Uninstantiate` và tắt sạch `CSRNG` cùng `entropy_src` để ứng dụng firmware tự khởi tạo lại chuỗi entropy bình thường.
     3. Xác minh chữ ký **ECDSA-P256** trên bộ nhân **Montgomery CIOS Mul256** (`CCCD_MONT_BASE`, offset `0x200–0x29F`, Shamir's trick) với khóa công khai nhúng trong `vp/boot_key.h`.
     4. Nếu hợp lệ: ghi cờ `VERIFIED` tại `0xF880` qua `flash_ctrl`, lập tức khóa quyền ghi/xóa toàn bộ 64 KiB flash (`lock_flash()` khóa `REGION_CFG_REGWEN_0` và `BANK_CFG_REGWEN`), thiết lập PMP khóa cứng (`RX` cho vùng firmware đã xác thực, `R` cho phần flash còn lại), in `SECURE_BOOT_OK\r\n` trên `UART1`, bật `FLASH_CTRL_EXEC`, thực thi `fence.i` và nhảy sang `0x20000080`.
     5. Nếu thất bại: khóa flash, in `SECURE_BOOT_FAIL\r\n` trên `UART1` và dừng (`wfi`).

### Tách biệt khóa giữa VP và firmware

- **`vp/boot_key.h`**: chứa tọa độ khóa công khai (`kBootPublicX`, `kBootPublicY`) nhúng trực tiếp vào Boot ROM của VP. Build `vp/` **không cần khóa riêng** (có thể trỏ sang thư mục chứa `boot_key.h` khác bằng `-DCCCD_BOOT_KEY_DIR=/path/to/dir`).
- **`sw/boot_dev_key.pem`**: khóa riêng P-256 phát triển mặc định dùng khi ký firmware ở `sw/` với `CCCD_SECURE_BOOT=ON` (khớp với `vp/boot_key.h`). Có thể ghi đè bằng `-DCCCD_BOOT_SIGNING_KEY=/path/to/key.pem`.
- **Xoay khóa thủ công (key rotation):** tạo khóa P-256 mới, xuất lại `vp/boot_key.h`, rồi build lại `vp/` và ký firmware bằng khóa mới:

```sh
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:prime256v1 -out /path/to/new_key.pem
python3 sw/tools/sign_fw.py public-key /path/to/new_key.pem vp/boot_key.h
cd vp && cmake --workflow --preset build-secure-boot
```

Khi build firmware với khóa mới:

```sh
cd sw/example/uart_echo
cmake --preset ninja-secure-boot -DCCCD_BOOT_SIGNING_KEY=/path/to/new_key.pem
cmake --build --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

### Build, nạp và kiểm thử Secure Boot

Terminal 1 — build và chạy VP với Boot ROM Secure Boot (rồi gõ `r` + Enter tại `vp:>> `):

```sh
cd vp
cmake --workflow --preset build-secure-boot
```

Terminal 2 — build và nạp firmware đã ký (áp dụng cho mọi example bằng `build-secure-boot`, ví dụ `uart_echo`; hoặc dùng `sw/example/secure_boot` vốn bật sẵn `CCCD_SECURE_BOOT=ON`):

```sh
cd sw/example/uart_echo
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

Trên phần cứng thật, thay `/dev/pts/X` bằng cổng `UART0` thật (`/dev/ttyUSB0`). Sau khi nạp xong (`Flash succeed`), gõ `reset` + Enter tại `vp:>> ` và theo dõi `vp/build/secure-boot/uart1.log` (hoặc `miniterm /dev/pts/Y 115200 --raw`): dòng `SECURE_BOOT_OK` xuất hiện ngay trước banner của ứng dụng; các lần gõ `reset` sau đó sẽ in `SECURE_BOOT_FAST_OK` và khởi động tức thì.

Để thử **từ chối image bị sửa đổi** (`SECURE_BOOT_FAIL`), sửa 1 byte trong file `.signed.bin` rồi nạp trực tiếp vào **`UART0` (`/dev/pts/X`)** bằng `sw/tools/flash_uart.py` (VP tự phát hiện dữ liệu đến trên `UART0` và reset chip vào bootloader — giữ nguyên cả hai PTY, không cần tắt VP), sau đó gõ `reset` tại `vp:>> `:

```sh
python3 -c '
data = bytearray(open("sw/example/uart_echo/build/secure-boot/sw/uart_echo.signed.bin", "rb").read())
data[0x80] ^= 0x01
open("/tmp/tampered.signed.bin", "wb").write(data)
'
python3 sw/tools/flash_uart.py --image /tmp/tampered.signed.bin --port /dev/pts/X
```

Khi gõ `reset`, Boot ROM sẽ từ chối nhảy vào ứng dụng và ghi `SECURE_BOOT_FAIL` ra `UART1` (`vp/build/secure-boot/uart1.log`).

Nếu muốn ký thủ công một file `.bin` bằng `sw/tools/sign_fw.py`:

```sh
python3 sw/tools/sign_fw.py sign sw/boot_dev_key.pem firmware.bin firmware.signed.bin
```

Manifest bắt đầu tại `0x2000f800`, gồm magic, phiên bản định dạng, độ dài firmware, offset điểm vào, và chữ ký P-256 dạng `r || s` little-endian. Chữ ký bao phủ firmware đã căn 4 byte và 16 byte metadata. Điểm vào là `0x20000080`. Giới hạn firmware là 62 KiB, dành trang cuối 2 KiB cho manifest. Ở chế độ Secure Boot, flash bị khóa ở chế độ chỉ đọc; chống rollback trên sản phẩm thực cần thêm bộ đếm hoặc phiên bản tối thiểu được bảo vệ trên phần cứng.

## Ví dụ OTBN

OTBN được ánh xạ tại `0x40010000` trên TL-UL. SoC nối hai cổng entropy RND và URND vào EDN, và nối cổng ứng dụng OTBN vào KMAC. VP dùng đáp ứng OTP mô phỏng với giá trị scrambling cố định.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `otbn`:

```sh
cd sw/example/otbn
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Mở cổng console **`UART1` (`/dev/pts/Y`)** bằng `python3 -m serial.tools.miniterm /dev/pts/Y 115200 --raw` (sau khi nạp xong qua UART0 và gõ `reset` tại `vp:>> `). Tại dấu nhắc `otbn>`, nhấn Enter để xác minh vector ECDSA-P256 của OpenTitan. Nhấn `n` để đổi một bit trong digest và kiểm tra chữ ký bị từ chối. Ibex nạp chương trình và dữ liệu vào OTBN, rồi đọc kết quả để so sánh giá trị R.

## Ví dụ Montgomery (`modexp` + CIOS `Mul256` / ECDSA-P256)

Khối ngoại vi tại `0x4000A000` (`hw/rtl/cccd_mont.sv`, giữ song song với OTBN) tích hợp hai động cơ số học Montgomery dùng chung một cổng TL-UL:

- **`0x000–0x1FF` (`secworks/modexp`)**: tính lũy thừa modulo $M^e \bmod N$ cho toán hạng độ dài thay đổi (RSA / ModExp) qua `HAL_MONT_ModExp()`.
- **`0x200–0x29F` (`hw/rtl/cccd_mont_mul256.sv`)**: bộ nhân Montgomery 256-bit word-serial 32-bit (CIOS, 1 bộ nhân $32 \times 32 \to 64$, thời gian hằng 153 chu kỳ) qua `HAL_MONT_Mul256*()`, phục vụ tầng xác minh chữ ký `CCCD_ECDSA_P256_Verify()` (`sw/middleware/src/cccd_ecdsa_p256.c`) có cùng định dạng dữ liệu little-endian với `vp/boot_rom/secure_boot.c`.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `montgomery`:

```sh
cd sw/example/montgomery
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Theo dõi kết quả qua `miniterm /dev/pts/Y 115200 --raw` (UART1) hoặc `tail -F vp/build/uart1.log` (sau khi nạp xong qua UART0 và gõ `reset` tại `vp:>> `). Self-test lúc khởi động kiểm tra các vector `modexp`, 3 phép nhân `Mul256` trên số nguyên tố $p$ và bậc $n$ của NIST P-256, cùng xác minh chữ ký ECDSA-P256 (cả hợp lệ lẫn lỗi 1 bit digest) trên chính vector OpenTitan trong `sw/example/otbn/p256_vector.h`, in `MONTGOMERY PASS` khi tất cả khớp.

## Kiến trúc SDK (`sw/`), Driver HAL và Middleware

`sw/` được tổ chức theo kiến trúc SDK kiểu STM32 hoàn toàn độc lập (target CMake `cccd_sdk`), không dùng bất kỳ thư viện OpenTitan DIF/MMIO nào:

- **`sw/arch/` (`cccd_arch`)**: lớp CMSIS gồm [cccd_types.h](sw/arch/include/cccd_types.h) (`__IO`/`__I`/`__O`, helper bit-field, `CCCD_MUBI4_*`), [cccd_memmap.h](sw/arch/include/cccd_memmap.h) và `sw/arch/soc_config.cmake` (đồng bộ từ `soc/soc_config.json`), [cccd.h](sw/arch/include/cccd.h), 12 header cấu trúc thanh ghi trong `sw/arch/include/regs/` (kiểm tra offset bằng `_Static_assert`), mã khởi động `sw/arch/startup/` (`startup_cccd.S`, `system_cccd.c`) và linker template `sw/arch/ld/flash.ld.in` (tự sinh cho cấu hình flash chuẩn/signed/32 KiB).
- **`sw/drivers/hal/` (`cccd_hal`)**: driver ngoại vi viết trực tiếp trên struct CMSIS của `sw/arch/`, dùng handle có trường `Instance` chứa địa chỉ IP và các hàm `HAL_*` polling trả `HAL_OK`, `HAL_ERROR` hoặc `HAL_TIMEOUT`. Header công khai nằm trong `sw/drivers/hal/include/`.
- **`sw/middleware/` (`cccd_middleware`)**: các module mật mã và giao thức tầng cao xây dựng trên HAL ([ECDSA-P256](sw/middleware/include/cccd_ecdsa_p256.h), [ISO 7816 T=0](sw/middleware/include/cccd_iso7816_t0.h), [ISO 14443A T=CL](sw/middleware/include/cccd_iso14443_tcl.h), [APDU dùng chung](sw/middleware/include/cccd_apdu.h)).

| Driver / Middleware | Chức năng |
| --- | --- |
| [UART](sw/drivers/hal/include/cccd_hal_uart.h) | Khởi tạo baudrate NCO, truyền và nhận polling qua `UART_TypeDef` (không phụ thuộc DIF/libgcc) |
| [AES](sw/drivers/hal/include/cccd_hal_aes.h) | Mã hóa và giải mã block 16 byte với khóa 128, 192 hoặc 256 bit trong ECB, CBC, CFB, OFB và CTR. Có API reseed và xóa khóa, IV và dữ liệu trong phần cứng. |
| [HMAC](sw/drivers/hal/include/cccd_hal_hmac.h) | SHA-256, SHA-384, SHA-512 và HMAC dùng các hàm băm đó |
| [KMAC](sw/drivers/hal/include/cccd_hal_kmac.h) | SHA3-224/256/384/512, SHAKE128/256 và KMAC128/256 |
| [Entropy source](sw/drivers/hal/include/cccd_hal_entropy_src.h) | Bật bộ điều hòa và chọn đường cấp seed cho CSRNG hoặc đọc seed 384 bit qua MMIO |
| [CSRNG](sw/drivers/hal/include/cccd_hal_csrng.h) | Bật CSRNG, khởi tạo, reseed, sinh dữ liệu và giải phóng instance phần mềm |
| [EDN](sw/drivers/hal/include/cccd_hal_edn.h) | Cấu hình auto-request, số block mỗi lệnh Generate và chu kỳ reseed |
| [RNG](sw/drivers/hal/include/cccd_hal_rng.h) | Facade gọn (`cccd_hal_rng.{h,c}`) bọc `ENTROPY_SRC + CSRNG` qua `HAL_RNG_Init()` / `HAL_RNG_GenerateBytes()` cho ứng dụng và applet |
| [Flash](sw/drivers/hal/include/cccd_hal_flash.h) | Khởi tạo controller, cấu hình quyền vùng dữ liệu, xóa trang 2 KiB, ghi và đọc word 32 bit qua FIFO |
| [ISO 7816](sw/drivers/hal/include/cccd_hal_iso7816.h) | Đọc/ghi byte contact ISO 7816, kiểm tra ATR và `HAL_ISO7816_HasRxByte()` polling không chặn (kèm middleware [T=0](sw/middleware/include/cccd_iso7816_t0.h) và cầu nối T=0↔APDU) |
| [ISO 14443A](sw/drivers/hal/include/cccd_hal_iso14443.h) | Cấu hình ATQA/SAK/UID (4B/7B), theo dõi trạng thái RF/Layer 3 và nhận/phát khung ISO 14443A (kèm middleware [T=CL](sw/middleware/include/cccd_iso14443_tcl.h) và [APDU dùng chung](sw/middleware/include/cccd_apdu.h)) |
| [Montgomery](sw/drivers/hal/include/cccd_hal_mont.h) | Lũy thừa modulo `HAL_MONT_ModExp()` (`modexp`) và nhân Montgomery 256-bit 153 chu kỳ `HAL_MONT_Mul256*()` (kèm middleware [ECDSA-P256](sw/middleware/include/cccd_ecdsa_p256.h)) |
| [OTBN](sw/drivers/hal/include/cccd_hal_otbn.h) | Nạp IMEM, đọc/ghi DMEM và chạy chương trình OTBN qua polling |

Để cấp entropy cho AES hoặc KMAC, khởi tạo lần lượt `HAL_ENTROPY_SRC_Init()`, `HAL_CSRNG_Init()` và `HAL_EDN_Init()` trước khi gọi hàm khởi tạo của AES hoặc KMAC.

## Mã nguồn và môi trường

- `soc/` là nguồn chân lý duy nhất cho cấu hình SoC: `soc/soc_config.json` (clock, baudrate, ROM/SRAM/Flash, bảng địa chỉ ngoại vi) và `soc/sync_soc_config.py` (chạy `python3 soc/sync_soc_config.py` để tái sinh độc lập các tệp `cccd_memmap.h` và `soc_config.cmake` cho `sw/` và `vp/`, hoặc `--check` để kiểm tra không lệch với `hw/rtl/cccd_soc_pkg.sv`).
- `hw/` chứa danh sách RTL SoC `hw/soc_rtl.cmake` (chọn bởi VP qua `-DCCCD_SOC_RTL_CMAKE=...`), RTL ghép nối SoC (`hw/rtl/cccd_top.sv`, `hw/rtl/cccd_soc_pkg.sv`, `hw/rtl/cccd_iso7816.sv`, `hw/rtl/cccd_iso14443*.sv`, `hw/rtl/cccd_mont*.sv`) và toàn bộ RTL của các IP đã vendor trong `hw/ip/<name>/rtl/` (giữ nguyên tên tệp gốc: `prim`, `prim_generic`, `tlul`, `ibex`, `uart`, `aes`, `hmac`, `kmac`, `entropy_src`, `csrng`, `edn`, `flash_ctrl`, `otbn`, `modexp`, `support`).
- `sw/` là SDK firmware **độc lập 100% với `vp/`** (`cccd_sdk`): kiến trúc CMSIS, `sw/arch/soc_config.cmake`, startup và linker template `sw/arch/ld/flash.ld.in`, driver HAL (`sw/drivers/hal/`, gồm cả `cccd_hal_rng.{h,c}` và `HAL_ISO7816_HasRxByte()`), middleware (`sw/middleware/`), công cụ host (`sw/tools/flash_uart.py`, `sw/tools/sign_fw.py`), khóa dev mặc định (`sw/boot_dev_key.pem`) và các firmware mẫu (`sw/example/`).
- `vp/` là dự án CMake **độc lập 100% với `sw/`** (`vp/CMakeLists.txt`, `vp/CMakePresets.json`, `vp/soc_config.cmake`):
  - **Seam RTL (`vp/rtl/`)**: `vp_top.sv` cố định theo Pin Contract (`clk`, `rst`, `uart0/1`, `card_*`, `rf_*`) gắn `uartdpi.sv`, tách biệt khỏi `soc_wrapper.sv` (adapter bọc `cccd_top`, flash/ROM loader và nguồn nhiễu RNG — chỉ cần thay `soc_wrapper.sv` + `-DCCCD_SOC_RTL_CMAKE=...` khi đổi SoC).
  - **Boot ROM tự chứa (`vp/boot_rom/`)**: tách theo trách nhiệm gồm `boot_rom.c`, `boot_flash.{h,c}`, `boot_uart.{h,c}`, `uart_boot.{h,c}`, `boot_ecdsa_p256.{h,c}` (chỉ biên dịch khi `CCCD_SECURE_BOOT=ON`), `secure_boot.{h,c}`, `bin_to_vmem.py`, cùng lớp CMSIS riêng `vp/boot_rom/arch/` (`cccd_memmap.h`, `soc_config.cmake`, `startup_rom.S`, linker template `rom.ld.in`) và khóa công khai `vp/boot_key.h`.
  - **Host VP (`vp/src/`)**: tách module gồm `main.cpp` (CLI + vòng lặp mô phỏng `VpRunner`), `vp_console.{h,cpp}` (vòng đời TTY/stdin và phân tích lệnh `vp:>>`), `uart_pty.cpp` (2 PTY Linux `uart0`/`uart1` kèm log flush độc lập), `iso7816_reader.{h,cpp}`, `iso14443_phy.{h,cpp}` (RF PHY Modified Miller/Manchester/CRC_A/FDT 1172/1236) và `iso14443_reader.{h,cpp}` (kịch bản kiểm thử Layer 2/3/4).
  - **Bộ kiểm thử hồi quy (`vp/tests/`)**: `vp_harness.py` (harness dùng chung), `run_all.py` (chạy toàn bộ normal + secure-boot) và các script độc lập `uart_echo.py`, `sha256.py`, `montgomery.py`, `iso7816_contact.py`, `iso14443.py`, `dual_interface.py`.
- `cmake/` chứa `riscv-toolchain.cmake` (LLVM cho RV32), `cccd-example.cmake` (build firmware và target `flash` không phụ thuộc VP) và `cccd-rtl.cmake` (tập hợp gói, nguồn và tệp lint RTL từ `hw/ip/` được include bởi `hw/soc_rtl.cmake`).

Khi công cụ nằm ở thư mục riêng, thêm các thư mục `bin/` vào `PATH` trước khi chạy workflow, hoặc truyền đường dẫn vào CMake:

- Với **firmware (`sw/example/<name>/`)** (chỉ cần toolchain RISC-V):

```sh
cmake --preset ninja -DRISCV_TOOLCHAIN_ROOT=/path/to/llvm
cmake --build --preset build
```

- Với **VP (`vp/`)** (cần cả Verilator và toolchain RISC-V cho Boot ROM):

```sh
cd vp
cmake --preset ninja \
  -Dverilator_DIR=/path/to/verilator/share/verilator \
  -DRISCV_TOOLCHAIN_ROOT=/path/to/llvm
cmake --build --preset build
```

Nếu dùng `source opentitan_env.sh` trước khi build `vp/`, CMake ưu tiên bản cài tại `VERILATOR_ROOT` và cập nhật đường dẫn Verilator đã lưu trong cache. Giá trị này có thể trỏ tới thư mục cài đặt hoặc thư mục `share/verilator`.

Khi chọn Verilator qua `PATH` mà chưa đặt `VERILATOR_ROOT`, có thể cập nhật cache trong `vp/` bằng:

```sh
cd vp
vp_verilator_root=$(verilator --getenv VERILATOR_ROOT)
cmake --preset ninja \
  -Dverilator_DIR="$vp_verilator_root" \
  -DVERILATOR_ROOT="$vp_verilator_root" \
  -U VERILATOR_BIN
cmake --workflow --preset build
```
