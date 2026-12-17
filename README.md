# cccd

cccd là SoC RV32 với Ibex, TL-UL, Boot ROM, flash, SRAM và các IP UART, AES, HMAC/SHA-2, KMAC/SHA-3, entropy_src, CSRNG, EDN, OTBN từ OpenTitan cùng các khối ISO 7816 contact và Montgomery (`modexp` + CIOS `Mul256`). Sau reset, Ibex chạy Boot ROM (tích hợp UART Bootloader v1 và tùy chọn Secure Boot) rồi thực thi firmware trực tiếp từ flash. VP là chương trình mô phỏng Verilator chạy độc lập trên Linux.

## Build và chạy

Toàn bộ RTL IP cần thiết (Ibex, TL-UL, UART, AES, HMAC, KMAC, `entropy_src`, CSRNG, EDN, `flash_ctrl`, OTBN, `modexp`, `prim`/`support`) đã được vendor trực tiếp vào `hw/ip/<tên_ip>/rtl/` (giữ nguyên tên tệp gốc), cùng `vp/rtl/uartdpi.sv` và `cmake/cccd-rtl.cmake` — hoàn toàn tự chứa trong repo, không phụ thuộc submodule hay thư viện ngoài. Kiến trúc build tách hoàn toàn phần mô phỏng **VP** (`vp/`) khỏi phần **SDK firmware** (`sw/`, `sw/example/*`):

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

Khi khởi động, VP mở PTY UART, in đường dẫn PTY và tệp log rồi **tạm dừng ở dấu nhắc `vp:>> `** (chip giữ ở trạng thái reset, chưa chạy chu kỳ nào):

```text
UART uart0: /dev/pts/X
UART log: .../vp/build/uart0.log
Type 'r' + Enter to run, 'h' for help.
vp:>> 
```

Nhờ tạm dừng sẵn tại `vp:>> `, bạn có thể mở terminal UART (`python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw` hoặc `screen /dev/pts/X`) **trước** để không bị mất các dòng log boot đầu tiên (`CCCD_BOOT_READY\r\n`), sau đó gõ `r` + Enter tại `vp:>> ` để bắt đầu chạy mô phỏng. Khi chạy, Boot ROM khởi tạo `flash_ctrl` và `uart0`, gửi lời chào `CCCD_BOOT_READY\r\n` rồi chờ nạp firmware qua UART.

Các lệnh tại dấu nhắc tương tác `vp:>> ` (không phân biệt hoa/thường):

| Lệnh | Chức năng |
| --- | --- |
| `r`, `run` | Bắt đầu hoặc tiếp tục chạy clock mô phỏng. |
| `p`, `pause` | Tạm dừng clock mô phỏng (CPU về 0%). |
| `reset` | Reset chip quay lại Boot ROM mà **giữ nguyên `/dev/pts/X`** — tiện nạp lại firmware mới mà không phải tắt VP hay mở lại terminal UART. |
| `s`, `status` | Hiển thị trạng thái (`RUNNING` / `PAUSED`), số chu kỳ `cycle` và `rst_ni`. |
| `h`, `help` | In danh sách lệnh. |
| `q`, `quit` | Thoát trình mô phỏng (tương đương `Ctrl+C`). |

Các tùy chọn dòng lệnh của `cccd-vp` khi chạy trực tiếp (`./build/cccd-vp` hoặc `./build/secure-boot/cccd-vp`):

- `--run`: chạy mô phỏng ngay lập tức mà không dừng chờ tại `vp:>> ` (phù hợp cho script/chạy không tương tác, vẫn nhận lệnh nếu gõ vào stdin).
- `--flash FW.bin`: **tùy chọn**, nạp sẵn vùng flash mô phỏng trước khi nhả reset (`./build/cccd-vp --flash /path/to/fw.bin`). Dù có `--flash` hay không, Boot ROM luôn chạy UART bootloader sau reset cho tới khi nhận lệnh `BOOT` (hoặc được nạp qua `sw/tools/flash_uart.py`).
- `--uart-log FILE`, `--cycles COUNT`: đổi tệp log UART hoặc giới hạn số chu kỳ chạy.
- Theo dõi toàn bộ log UART (kể cả khi chưa mở PTY):

```sh
tail -F vp/build/uart0.log
# Hoặc với Secure Boot:
tail -F vp/build/secure-boot/uart0.log
```

Dừng VP bằng lệnh `q` tại `vp:>> ` hoặc `Ctrl+C` ở terminal chạy mô phỏng.

### Bước 2: Build example và nạp firmware qua UART

Mở terminal thứ hai, vào bất kỳ example nào trong `sw/example/<name>/`, build rồi nạp qua cổng UART `/dev/pts/X` mà VP vừa in ra:

```sh
cd sw/example/uart_echo
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Với bản **Secure Boot** (dùng với `./build/secure-boot/cccd-vp`):

```sh
cd sw/example/uart_echo
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

**Chạy trên phần cứng thật (FPGA/board):** dùng cùng lệnh trên, chỉ thay `/dev/pts/X` bằng cổng serial thật (ví dụ `/dev/ttyUSB0`):

```sh
cmake -E env CCCD_UART_PORT=/dev/ttyUSB0 cmake --build --preset build --target flash
# Hoặc với Secure Boot:
cmake -E env CCCD_UART_PORT=/dev/ttyUSB0 cmake --build --preset build-secure-boot --target flash
```

Sau khi nạp xong và Boot ROM nhảy sang firmware, mở terminal nối tiếp tới đúng cổng để tương tác với ứng dụng:

```sh
screen /dev/pts/X
# Hoặc:
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Image firmware nằm ở `build/sw/<name>.bin` (hoặc `build/secure-boot/sw/<name>.signed.bin` khi bật Secure Boot), kèm tệp `.elf` để tra symbol/địa chỉ.

### Giao thức CCCD UART Bootloader v1

Boot ROM (`vp/boot_rom/boot_rom.c`, `vp/boot_rom/uart_boot.c`, xây dựng trên lớp CMSIS tự chứa `vp/boot_rom/arch/`) không phụ thuộc SDK `sw/` hay HAL và luôn vào chế độ chờ nạp sau mỗi lần reset:

1. Khởi tạo `flash_ctrl`, bật tạm quyền đọc/ghi/xóa trên region 0 (không khóa `REGWEN` để `secure_boot_verify()` hoặc firmware vẫn cấu hình được sau đó), cấu hình `uart0` ở `115200 8N1` và phát `CCCD_BOOT_READY\r\n`.
2. Giao tiếp theo khung nhị phân:
   - **Request (Host → Chip):** magic `"CCCD"` (4 byte) + `cmd` (1 byte) + `reserved[3]` + `addr` (uint32 LE) + `len` (uint32 LE) + `data[0..256]` + IEEE 802.3 `CRC32` (uint32 LE phủ từ `cmd` đến hết `data`).
   - **Response (Chip → Host, 12 byte):** magic `"RSP!"` (4 byte) + `status` (`0x00=OK`, `0x01=ERR_CRC`, `0x02=ERR_PARAM`, `0x03=ERR_FLASH`, `0x04=ERR_CMD`) + `cmd` + `reserved[2]` + `info` (uint32 LE).
   - Các lệnh: `0x01 SYNC` (trả hình học flash `page_size << 16 | num_pages`), `0x02 ERASE_PAGE`, `0x03 WRITE_CHUNK` (4–256 byte, căn 4 byte), `0x04 BOOT`.
3. Công cụ host `sw/tools/flash_uart.py` (chỉ dùng Python 3 stdlib, không cần `pyserial`) tự động bỏ qua các trang 2 KiB và các chunk 256 byte chứa toàn `0xFF` (giúp nạp nhanh cả file `.signed.bin` có manifest ở trang cuối), tự thử lại khi gặp `ERR_CRC`/timeout, rồi gửi `BOOT`.
4. Khi nhận `BOOT`, Boot ROM tắt quyền ghi/xóa region 0, gửi `RSP! OK`, chờ `UART_STATUS.TXIDLE`, dọn sạch UART, chạy `secure_boot_verify()` (nếu `CCCD_SECURE_BOOT=ON`), bật `FLASH_CTRL_EXEC`, thực thi `fence.i` và nhảy tới `0x20000080`.

## Bản đồ bộ nhớ khi boot

| Vùng | Địa chỉ | Dung lượng |
| --- | --- | --- |
| Boot ROM | `0x00040000` | 16 KiB |
| SRAM | `0x10000000` | 16 KiB |
| Flash dữ liệu | `0x20000000` | 64 KiB, hai bank 32 KiB |
| Thanh ghi `flash_ctrl` | `0x40008000` | 512 byte |
| Thanh ghi ISO 7816 contact | `0x40009000` | 4 KiB |
| Thanh ghi Montgomery (`modexp` + `Mul256`) | `0x4000A000` | 4 KiB |
| Thanh ghi OTBN | `0x40010000` | 64 KiB |

Khi bắt đầu mô phỏng, vùng Boot ROM chứa mã đã build từ `vp/boot_rom/` và nhúng sẵn vào `cccd-vp`. Vùng flash khởi đầu trống (`0xff`) trừ khi truyền `--flash`. Ibex bắt đầu tại `0x00040080`, chạy `flash_ctrl` init, mở UART Bootloader v1 chờ nạp image và lệnh `BOOT`, xác minh chữ ký (nếu bật Secure Boot), rồi bật `EXEC`, chạy `fence.i` và nhảy sang `0x20000080`. Startup của firmware cài vector ngắt, chép `.data` từ flash vào SRAM, xóa `.bss` rồi gọi `main`.

Trong VP, `prim_flash` mô phỏng bộ nhớ vật lý. Thao tác đọc, ghi chương trình và xóa của CPU đi qua controller. Scrambling bị tắt và đầu nối OTP dùng đáp ứng mô phỏng.

## Terminal UART

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `uart_terminal`:

```sh
cd sw/example/uart_terminal
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào đúng cổng `/dev/pts/X` (hoặc `/dev/ttyUSB0` trên phần cứng thật) bằng `miniterm`:

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Tại dấu nhắc `cccd>`, gõ `help`, `echo Xin chao`, `clear` hoặc `info` rồi nhấn Enter. Dùng Backspace để sửa dòng và `Ctrl+]` để thoát `miniterm`. Firmware nằm trong `sw/example/uart_terminal/build/sw/`, còn log UART của VP nằm trong `vp/build/uart0.log`.

## Kiểm tra

Do `vp/` và `sw/example/*` đã tách độc lập, việc kiểm tra gồm các bước sau:

1. **Build kiểm tra VP và Boot ROM** (chỉ build không chạy mô phỏng, cả cấu hình thường và Secure Boot):

```sh
cd vp
cmake --preset ninja && cmake --build --preset build --target cccd-vp
cmake --preset ninja-secure-boot && cmake --build --preset build-secure-boot --target cccd-vp
```

2. **Build kiểm tra các example** (cả `build` và `build-secure-boot`, không cần Verilator):

```sh
cd sw/example/uart_echo
cmake --workflow --preset build
cmake --workflow --preset build-secure-boot
```

3. **Kiểm tra nạp UART và chạy trên VP / phần cứng thật**:
   - Chạy VP (`cd vp && cmake --workflow --preset build` hoặc `build-secure-boot`), gõ `r` + Enter tại `vp:>> ` rồi nạp bằng `cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash` (hoặc `build-secure-boot`). Có thể gõ `reset` tại `vp:>> ` để quay lại Boot ROM và nạp lại ngay trên cùng `/dev/pts/X`.
   - Quan sát đầu ra trong `vp/build/uart0.log` (hoặc `vp/build/secure-boot/uart0.log`) và tương tác qua `miniterm` / `screen`.
   - Với Secure Boot, kiểm tra chuỗi `SECURE_BOOT_OK` trước banner ứng dụng và thử nạp image bị sửa đổi để xác nhận `SECURE_BOOT_FAIL` (xem mục **Secure boot** bên dưới).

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

Kết nối tới đúng cổng PTY vừa nạp:

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Tại dấu nhắc `aes>`, nhập văn bản hoặc dùng `hex:` theo sau là các cặp chữ số hex, rồi nhấn Enter. Giới hạn là 256 byte dữ liệu mỗi dòng. Firmware chia dữ liệu thành các block 16 byte và thêm byte `00` nếu block cuối còn thiếu. Với đầu vào 35 byte (khi VP bật `CCCD_AES_ROUND_TRACE=ON`), VP in ba bảng, bắt đầu bằng `Block 1/3`, rồi in một dòng `Ciphertext` chứa kết quả ghép theo thứ tự block.

Thử `hex:00112233445566778899aabbccddeeff` để kiểm tra một block. Ciphertext của vector này là `69c4e0d86a7b0430d8cdb78070b4c55a`. Dùng `tail -F vp/build/uart0.log` để theo dõi cùng kết quả.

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

Các khối được nối vào cùng bus TL-UL và dùng chung clock/reset của SoC. Bản đồ địa chỉ được khai báo tĩnh trong `hw/rtl/cccd_soc_pkg.sv` (RTL) và `sw/arch/include/cccd_memmap.h` (SDK firmware, được include sẵn qua `cccd.h`).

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

Kết nối tới đúng PTY VP vừa in ra (hoặc `/dev/ttyUSB0` trên phần cứng thật):

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Nhập chuỗi tại dấu nhắc `sha256>` rồi nhấn Enter. Nhấn Backspace để sửa văn bản, hoặc Enter trên dòng rỗng để băm chuỗi rỗng. Mỗi dòng tối đa 1024 byte, gồm cả byte UTF-8. Firmware giữ nguyên dấu cách và bỏ ký tự kết thúc dòng khỏi dữ liệu băm. Dòng vượt giới hạn sẽ được báo lỗi để nhập lại.

```text
sha256> abc
SHA-256 = ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
sha256>
```

Đối chiếu kết quả trên máy tính bằng `python3 -c 'import hashlib; print(hashlib.sha256(input().encode("utf-8")).hexdigest())'` rồi nhập cùng chuỗi. Thoát `miniterm` bằng `Ctrl+]`. Log đầy đủ nằm tại `vp/build/uart0.log`.

## Ví dụ KMAC128

Example `kmac` tính tag KMAC128 dài 32 byte bằng khối KMAC OpenTitan. Firmware dùng các driver HAL để khởi tạo `entropy_src → CSRNG → EDN → KMAC`, rồi chạy vector số 1 trong bộ ví dụ của NIST. Sau khi in `NIST KMAC128 self-test PASS`, firmware nhận từng dòng văn bản qua UART và in tag dạng hex. [Vector kiểm thử KMAC của NIST](https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Standards-and-Guidelines/documents/examples/KMAC_samples.pdf)

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `kmac`:

```sh
cd sw/example/kmac
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào cổng UART:

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Tại `kmac>`, nhập tối đa 256 byte văn bản rồi nhấn Enter. Example dùng khóa minh họa công khai gồm các byte từ `40` đến `5f` và chuỗi tùy biến rỗng. Thử nhập `abc`, rồi `abd` để xem tag thay đổi. Mỗi tag cũng xuất hiện trong `vp/build/uart0.log`.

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

Kết nối vào cổng UART:

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Firmware tự in một dòng `Seed (384 bits)` lúc khởi động. Mỗi lần nhấn Enter tại `entropy>`, firmware đọc seed kế tiếp và in 12 word 32 bit theo thứ tự đọc thanh ghi. Log nằm trong `vp/build/uart0.log`. Trong VP, RTL `entropy_src` xử lý các mẫu giả ngẫu nhiên do nguồn mô phỏng cung cấp.

## Ví dụ CSRNG

Example `csrng` sinh số giả ngẫu nhiên bằng CSRNG của OpenTitan. Khi khởi động, firmware cấu hình `ENTROPY_SRC` cấp seed 384 bit cho CSRNG qua phần cứng (`RouteToSoftware = false`). Firmware bật giao diện lệnh cho CPU (`EnableSoftwareApp = true`), gọi `HAL_CSRNG_Instantiate()` để khởi tạo trạng thái từ seed, rồi gọi `HAL_CSRNG_Generate()` để in block 128 bit đầu tiên.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`). Ở terminal thứ hai, build và nạp `csrng`:

```sh
cd sw/example/csrng
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối vào cổng UART:

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Nhấn **Enter** tại `csrng>` để sinh block tiếp theo từ trạng thái hiện tại. Dòng `Random (128 bits)` gồm bốn word 32 bit theo thứ tự CPU đọc thanh ghi `GENBITS`. Nhấn riêng phím **r** để gọi `HAL_CSRNG_Reseed()`. Khi thấy `Reseeded from ENTROPY_SRC.`, nhấn **Enter** để sinh block từ trạng thái vừa cập nhật. Có thể xem lại toàn bộ đầu ra ở `vp/build/uart0.log`.

## Ví dụ ISO 7816 contact

Example `iso7816_contact` mô phỏng CCCD ở vai trò thẻ T=0. Đầu đọc trong VP cấp clock 3,6864 MHz và điều khiển `RST`, rồi trao đổi từng bit trên đường `I/O` bán song công. IP phía thẻ phát ATR `3B 00` ngay cả khi Ibex còn chạy Boot ROM. Firmware dùng HAL MMIO và lớp T=0 để xử lý `SELECT AID` cho AID demo `F0 43 43 43 44 01` và lệnh đọc phiên bản `80 CA 00 00 01`.

Bật đầu đọc ISO 7816 tích hợp trên VP bằng `-DCCCD_ISO7816_READER=ON`:

```sh
cd vp
cmake --preset ninja -DCCCD_ISO7816_READER=ON
cmake --build --preset build
```

(Gõ `r` + Enter tại `vp:>> ` để chạy.)

Ở terminal thứ hai, build và nạp `iso7816_contact` qua UART:

```sh
cd sw/example/iso7816_contact
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Đầu đọc tự chạy một phiên và in `ISO7816 PASS` trong terminal VP nếu các phản hồi đúng. Nó kiểm tra thời điểm bắt đầu ATR, parity, mã trạng thái khi chưa chọn ứng dụng hoặc gửi sai độ dài, rồi chọn AID và đọc phiên bản. Để chạy cùng phiên qua Secure Boot, bật thêm `ninja-secure-boot` ở VP (`cmake --preset ninja-secure-boot -DCCCD_ISO7816_READER=ON && cmake --build --preset build-secure-boot`, gõ `r` tại `vp:>> `) rồi build và nạp example bằng preset Secure Boot:

```sh
cd sw/example/iso7816_contact
cmake --workflow --preset build-secure-boot
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build-secure-boot --target flash
```

IP phát ATR tự động. FIFO nhận giữ header T=0 đầu tiên trong lúc ROM nạp và xác minh firmware. Software đọc/ghi qua ba thanh ghi 32 bit.

| Offset | Thanh ghi | Nội dung |
| --- | --- | --- |
| `0x00` | `STATUS` | Bit 0 phiên hoạt động, bit 1 ATR hoàn tất, bit 2 RX có dữ liệu, bit 3 TX có chỗ, bit 4 RX tràn. |
| `0x04` | `RXDATA` | Đọc và lấy một byte khỏi FIFO. Bit 31 dữ liệu hợp lệ, bit 8 lỗi parity hoặc framing, bit 7–0 là byte nhận. |
| `0x08` | `TXDATA` | Ghi byte cần phát vào bit 7–0. |

Bản demo dùng direct convention, 372 chu kỳ clock đầu đọc mỗi ETU và polling. Khi gặp lỗi ký tự, firmware chờ đầu đọc reset phiên. Phạm vi còn lại của chuẩn gồm PPS, T=1, cơ chế truyền lại ký tự và lớp điện của tiếp điểm vật lý.

## Ví dụ flash_ctrl

Example `flash_ctrl` chạy firmware từ bank 0 và dùng trang cuối của bank 1 tại `0x2000f800` để thử xóa, ghi bốn word, đọc lại và so sánh. Lệnh ghi đi qua hai cửa sổ ghi 64 byte. Sau đó example xóa lại trang và kiểm tra các word đã ghi trở về `0xffffffff`. UART in `Flash demo PASS` khi toàn bộ thao tác thành công.

Chạy VP ở terminal thứ nhất (`cd vp && ./build/cccd-vp`, dùng bản không bật Secure Boot vì Secure Boot khóa ghi/xóa flash). Ở terminal thứ hai, build và nạp `flash_ctrl`:

```sh
cd sw/example/flash_ctrl
cmake --workflow --preset build
cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash
```

Kết nối tới cổng UART:

```sh
python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw
```

Tại dấu nhắc `flash>`, nhấn Enter để chạy demo. Kết quả xuất hiện ngay trong terminal và có thể nhấn Enter lần nữa để chạy lại. Log UART nằm ở `vp/build/uart0.log`.

## Secure boot

Khi bật `CCCD_SECURE_BOOT=ON` ở `vp/`, Boot ROM (`vp/boot_rom/boot_rom.c` + `vp/boot_rom/uart_boot.c` + `vp/boot_rom/secure_boot.c`) chạy chu trình xác minh ECDSA-P256 ngay sau khi UART Bootloader nhận lệnh `BOOT`:

1. Khóa quyền ghi/xóa toàn bộ 64 KiB flash (`lock_flash()` khóa `REGION_CFG_REGWEN_0` và `BANK_CFG_REGWEN`).
2. Kiểm tra manifest tại `0x2000f800` (magic `"CCCD"`, phiên bản `1`, điểm vào `0x80`, kích thước căn 4 byte và không tràn sang trang manifest).
3. Tính SHA-256 phủ firmware và 16 byte header manifest bằng khối **HMAC** OpenTitan (`CCCD_HMAC_BASE`).
4. Khởi tạo **`entropy_src → CSRNG`** (chế độ FIPS) để sinh 12 word ngẫu nhiên phục vụ **ngẫu nhiên hóa tọa độ Jacobian** ($\lambda, \lambda^2, \lambda^3$) và **random jitter** chống phân tích kênh kề; sau khi sinh xong, Boot ROM gọi `Uninstantiate` và tắt sạch `CSRNG` cùng `entropy_src` về trạng thái reset để ứng dụng firmware có thể tự khởi tạo lại chuỗi entropy (`entropy_src → CSRNG → EDN`) bình thường.
5. Xác minh chữ ký **ECDSA-P256** trên bộ nhân **Montgomery CIOS Mul256** (`CCCD_MONT_BASE`, offset `0x200–0x29F`, phương pháp Shamir's trick) với khóa công khai nhúng trong Boot ROM.
6. Thiết lập PMP khóa cứng (`RX` cho vùng firmware đã xác thực, `R` cho phần flash còn lại), in `SECURE_BOOT_OK\r\n` (hoặc `SECURE_BOOT_FAIL\r\n` nếu từ chối), bật `FLASH_CTRL_EXEC`, thực thi `fence.i` và nhảy sang `0x20000080`.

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

Trên phần cứng thật, thay `/dev/pts/X` bằng `/dev/ttyUSB0`. Kiểm tra `vp/build/secure-boot/uart0.log` (hoặc trên `miniterm`): dòng `SECURE_BOOT_OK` xuất hiện ngay trước banner của ứng dụng.

Để thử **từ chối image bị sửa đổi** (`SECURE_BOOT_FAIL`), gõ `reset` ngay tại `vp:>> ` (giữ nguyên `/dev/pts/X`, không cần tắt VP), sửa 1 byte trong file `.signed.bin` rồi nạp trực tiếp bằng `sw/tools/flash_uart.py`:

```sh
python3 -c '
data = bytearray(open("sw/example/uart_echo/build/secure-boot/sw/uart_echo.signed.bin", "rb").read())
data[0x80] ^= 0x01
open("/tmp/tampered.signed.bin", "wb").write(data)
'
python3 sw/tools/flash_uart.py --image /tmp/tampered.signed.bin --port /dev/pts/X
```

Boot ROM sẽ từ chối nhảy vào ứng dụng và ghi `SECURE_BOOT_FAIL` ra UART (`vp/build/secure-boot/uart0.log`).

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

Mở cổng `/dev/pts/X` (hoặc `/dev/ttyUSB0`) bằng `python3 -m serial.tools.miniterm /dev/pts/X 115200 --raw`. Tại dấu nhắc `otbn>`, nhấn Enter để xác minh vector ECDSA-P256 của OpenTitan. Nhấn `n` để đổi một bit trong digest và kiểm tra chữ ký bị từ chối. Ibex nạp chương trình và dữ liệu vào OTBN, rồi đọc kết quả để so sánh giá trị R.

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

Theo dõi kết quả qua `miniterm /dev/pts/X 115200 --raw` hoặc `tail -F vp/build/uart0.log`. Self-test lúc khởi động kiểm tra các vector `modexp`, 3 phép nhân `Mul256` trên số nguyên tố $p$ và bậc $n$ của NIST P-256, cùng xác minh chữ ký ECDSA-P256 (cả hợp lệ lẫn lỗi 1 bit digest) trên chính vector OpenTitan trong `sw/example/otbn/p256_vector.h`, in `MONTGOMERY PASS` khi tất cả khớp.

## Kiến trúc SDK (`sw/`), Driver HAL và Middleware

`sw/` được tổ chức theo kiến trúc SDK kiểu STM32 hoàn toàn độc lập (target CMake `cccd_sdk`), không dùng bất kỳ thư viện OpenTitan DIF/MMIO nào:

- **`sw/arch/` (`cccd_arch`)**: lớp CMSIS tĩnh gồm [cccd_types.h](sw/arch/include/cccd_types.h) (`__IO`/`__I`/`__O`, helper bit-field, `CCCD_MUBI4_*`), [cccd_memmap.h](sw/arch/include/cccd_memmap.h), [cccd.h](sw/arch/include/cccd.h), 11 header cấu trúc thanh ghi trong `sw/arch/include/regs/` (kiểm tra offset bằng `_Static_assert`), mã khởi động `sw/arch/startup/` (`startup_cccd.S`, `system_cccd.c`) và các linker script tĩnh `sw/arch/ld/` (`flash.ld`, `flash_signed.ld`, `flash_32k.ld`).
- **`sw/drivers/hal/` (`cccd_hal`)**: driver ngoại vi viết trực tiếp trên struct CMSIS của `sw/arch/`, dùng handle có trường `Instance` chứa địa chỉ IP và các hàm `HAL_*` polling trả `HAL_OK`, `HAL_ERROR` hoặc `HAL_TIMEOUT`. Header công khai nằm trong `sw/drivers/hal/include/`.
- **`sw/middleware/` (`cccd_middleware`)**: các module mật mã và giao thức tầng cao xây dựng trên HAL ([ECDSA-P256](sw/middleware/include/cccd_ecdsa_p256.h), [ISO 7816 T=0](sw/middleware/include/cccd_iso7816_t0.h)).

| Driver / Middleware | Chức năng |
| --- | --- |
| [UART](sw/drivers/hal/include/cccd_hal_uart.h) | Khởi tạo baudrate NCO, truyền và nhận polling qua `UART_TypeDef` (không phụ thuộc DIF/libgcc) |
| [AES](sw/drivers/hal/include/cccd_hal_aes.h) | Mã hóa và giải mã block 16 byte với khóa 128, 192 hoặc 256 bit trong ECB, CBC, CFB, OFB và CTR. Có API reseed và xóa khóa, IV và dữ liệu trong phần cứng. |
| [HMAC](sw/drivers/hal/include/cccd_hal_hmac.h) | SHA-256, SHA-384, SHA-512 và HMAC dùng các hàm băm đó |
| [KMAC](sw/drivers/hal/include/cccd_hal_kmac.h) | SHA3-224/256/384/512, SHAKE128/256 và KMAC128/256 |
| [Entropy source](sw/drivers/hal/include/cccd_hal_entropy_src.h) | Bật bộ điều hòa và chọn đường cấp seed cho CSRNG hoặc đọc seed 384 bit qua MMIO |
| [CSRNG](sw/drivers/hal/include/cccd_hal_csrng.h) | Bật CSRNG, khởi tạo, reseed, sinh dữ liệu và giải phóng instance phần mềm |
| [EDN](sw/drivers/hal/include/cccd_hal_edn.h) | Cấu hình auto-request, số block mỗi lệnh Generate và chu kỳ reseed |
| [Flash](sw/drivers/hal/include/cccd_hal_flash.h) | Khởi tạo controller, cấu hình quyền vùng dữ liệu, xóa trang 2 KiB, ghi và đọc word 32 bit qua FIFO |
| [ISO 7816](sw/drivers/hal/include/cccd_hal_iso7816.h) | Đọc/ghi byte contact ISO 7816 và kiểm tra trạng thái ATR (kèm middleware [T=0](sw/middleware/include/cccd_iso7816_t0.h)) |
| [Montgomery](sw/drivers/hal/include/cccd_hal_mont.h) | Lũy thừa modulo `HAL_MONT_ModExp()` (`modexp`) và nhân Montgomery 256-bit 153 chu kỳ `HAL_MONT_Mul256*()` (kèm middleware [ECDSA-P256](sw/middleware/include/cccd_ecdsa_p256.h)) |
| [OTBN](sw/drivers/hal/include/cccd_hal_otbn.h) | Nạp IMEM, đọc/ghi DMEM và chạy chương trình OTBN qua polling |

Để cấp entropy cho AES hoặc KMAC, khởi tạo lần lượt `HAL_ENTROPY_SRC_Init()`, `HAL_CSRNG_Init()` và `HAL_EDN_Init()` trước khi gọi hàm khởi tạo của AES hoặc KMAC.

## Mã nguồn và môi trường

- `hw/` chứa RTL ghép nối SoC (`hw/rtl/cccd_top.sv`, `hw/rtl/cccd_soc_pkg.sv` tĩnh, `hw/rtl/cccd_iso7816.sv`, `hw/rtl/cccd_mont*.sv`) và toàn bộ RTL của các IP đã vendor trong `hw/ip/<name>/rtl/` (giữ nguyên tên tệp gốc: `prim`, `prim_generic`, `tlul`, `ibex`, `uart`, `aes`, `hmac`, `kmac`, `entropy_src`, `csrng`, `edn`, `flash_ctrl`, `otbn`, `modexp`, `support`).
- `sw/` là SDK firmware độc lập (`cccd_sdk`): kiến trúc CMSIS & startup/linker tĩnh (`sw/arch/`), driver HAL (`sw/drivers/hal/`), middleware (`sw/middleware/`), công cụ host (`sw/tools/flash_uart.py`, `sw/tools/sign_fw.py`), khóa dev mặc định (`sw/boot_dev_key.pem`) và các firmware mẫu (`sw/example/`).
- `vp/` là dự án CMake hoàn toàn độc lập với `sw/` (`vp/CMakeLists.txt`, `vp/CMakePresets.json`): chứa toàn bộ mã nguồn Boot ROM tự chứa bên trong `vp/boot_rom/` (`arch/` với struct CMSIS + `startup_rom.S` + `rom.ld` tĩnh, `boot_rom.c`, `uart_boot.{h,c}`, `secure_boot.{h,c}`, `bin_to_vmem.py`), khóa công khai tĩnh `vp/boot_key.h`, trình mô phỏng `cccd-vp`, và `vp/rtl/uartdpi.sv` nối PTY Linux + tệp log (`vp/build/uart0.log`). Khi hàng đợi PTY đầy, log vẫn nhận toàn bộ đầu ra UART.
- `cmake/` chứa `riscv-toolchain.cmake` (LLVM cho RV32), `cccd-example.cmake` (build firmware và target `flash` không phụ thuộc VP) và `cccd-rtl.cmake` (tập hợp gói, nguồn và tệp lint RTL từ `hw/ip/` dành cho `vp/`).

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
