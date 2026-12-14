# cccd

cccd là SoC RV32 với Ibex, TL-UL, Boot ROM, flash, SRAM và các IP UART, AES, HMAC/SHA-2, KMAC/SHA-3, entropy_src, CSRNG và EDN từ OpenTitan. Sau reset, Ibex chạy Boot ROM rồi thực thi firmware trực tiếp từ flash của OpenTitan. VP là chương trình mô phỏng Verilator chạy trên Linux.

## Build và chạy

Repo chứa các nguồn OpenTitan cần để build firmware và VP trong `third_party/opentitan/`. Trên Linux, chuẩn bị CMake 3.25 trở lên, Ninja, Python 3, trình biên dịch C++17, Verilator, LLVM hỗ trợ RISC-V (`clang`, `ld.lld`) và `llvm-objcopy` hoặc GNU `objcopy` từ binutils. VP đã được kiểm tra với Verilator 5.048.

Khi các công cụ có trên `PATH`, vào example từ thư mục repo và build bằng một lệnh.

```sh
cd sw/example/uart_echo
cmake --workflow --preset build
```

Thư mục `build/` nằm trong example. Boot ROM được nhúng vào `build/vp/cccd-vp` khi build VP. Image flash nằm ở `build/sw/uart_echo.bin`. Các file ELF tương ứng dùng để tra symbol và địa chỉ.

Để chạy VP, dùng target `run_vp` từ cùng thư mục example. Target này cũng build lại khi mã nguồn thay đổi.

```sh
cmake --build build --target run_vp
```

VP in đường dẫn PTY khi khởi động. Mở terminal khác, thay `N` bằng số VP báo, rồi gõ ký tự để kiểm tra echo.

```sh
screen /dev/pts/N
```

Để theo dõi UART qua log, chạy lệnh sau từ thư mục example. Log nhận cả lời chào ngay cả khi chưa mở PTY.

```sh
tail -F build/uart0.log
```

Dừng VP bằng Ctrl+C ở terminal chạy mô phỏng. VP mặc định nạp image flash của example. Để chọn image flash khác, chạy từ thư mục example.

```sh
build/vp/cccd-vp --flash build/sw/uart_echo.bin
```

## Bản đồ bộ nhớ khi boot

| Vùng | Địa chỉ | Dung lượng |
| --- | --- | --- |
| Boot ROM | `0x00040000` | 16 KiB |
| SRAM | `0x10000000` | 16 KiB |
| Flash dữ liệu | `0x20000000` | 64 KiB, hai bank 32 KiB |
| Thanh ghi `flash_ctrl` | `0x40008000` | 512 byte |
| Thanh ghi ISO 7816 contact | `0x40009000` | 4 KiB |
| Thanh ghi Montgomery (`modexp`) | `0x4000A000` | 4 KiB |

Khi bắt đầu mô phỏng, vùng Boot ROM chứa mã đã nhúng trong VP. VP nạp image flash từ file trước khi nhả reset. Ibex bắt đầu tại `0x00040080`. Với cấu hình build thường, Boot ROM ghi `INIT`, chờ `STATUS.INITIALIZED`, bật quyền đọc mặc định, ghi `EXEC` và chuyển đến `0x20000080`. Startup của firmware cài vector ngắt, chép `.data` từ flash vào SRAM, xóa `.bss` rồi gọi `main`.

Trong VP, `prim_flash` mô phỏng bộ nhớ vật lý. Mỗi lần chạy mới, các byte còn lại của vùng dữ liệu có giá trị `0xff`. Thao tác đọc, ghi chương trình và xóa của CPU đi qua controller. Scrambling bị tắt và đầu nối OTP dùng đáp ứng mô phỏng.

## Terminal UART

Từ thư mục gốc của repo, build và chạy example `uart_terminal`:

```sh
cd sw/example/uart_terminal
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở terminal thứ hai, thay `N` bằng số PTY VP in ra và kết nối bằng pySerial:

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Tại dấu nhắc `cccd>`, gõ `help`, `echo Xin chao`, `clear` hoặc `info` rồi nhấn Enter. Dùng Backspace để sửa dòng và `Ctrl+]` để thoát `miniterm`. Firmware và log UART nằm trong `sw/example/uart_terminal/build/`.

## Kiểm tra

Từ thư mục example, chạy:

```sh
ctest --test-dir build --output-on-failure
```

Bài kiểm tra chờ lời chào trong log, mở PTY, gửi dữ liệu nhị phân và kiểm tra byte trả về ở cả PTY lẫn log.

## Terminal AES-128 trên VP

Example `aes` mã hóa AES-128 ECB bằng khối AES OpenTitan. Firmware gọi HAL khởi tạo `entropy_src → CSRNG → EDN`, gọi `HAL_AES_Init()` với khóa minh họa `000102030405060708090a0b0c0d0e0f`, rồi gọi `HAL_AES_ProcessBlock()` cho từng block. Driver nạp dữ liệu qua MMIO và đọc ciphertext từ `DATA_OUT_0..3`.

Khi build example này, VP theo dõi datapath của AES và ghi bảng state sau `AddRoundKey` vào cùng terminal và log UART. Vòng 0 là phép XOR với khóa ban đầu. Vòng 10 lấy state từ đầu ra cuối của cipher core. Bảng dùng tín hiệu RTL chỉ có trong mô phỏng của example.

```sh
cd sw/example/aes
cmake --workflow --preset build
cmake --build build --target run_vp
```

Firmware nằm trong `build/sw/`. Mở terminal thứ hai, thay `N` bằng số PTY VP in ra, rồi kết nối qua UART.

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Tại dấu nhắc `aes>`, nhập văn bản hoặc dùng `hex:` theo sau là các cặp chữ số hex, rồi nhấn Enter. Giới hạn là 256 byte dữ liệu mỗi dòng. Firmware chia dữ liệu thành các block 16 byte và thêm byte `00` nếu block cuối còn thiếu. Với đầu vào 35 byte, VP sẽ in ba bảng, bắt đầu bằng `Block 1/3`, rồi in một dòng `Ciphertext` chứa kết quả ghép theo thứ tự block.

Thử `hex:00112233445566778899aabbccddeeff` để kiểm tra một block. Ciphertext của vector này là `69c4e0d86a7b0430d8cdb78070b4c55a`. Dùng `tail -F build/uart0.log` trong thư mục example để theo dõi cùng kết quả.

## Khối AES phần cứng

AES của OpenTitan nối vào bus TL-UL tại `0x40001000–0x400010ff`. Firmware lấy địa chỉ cơ sở từ `CCCD_AES_BASE` trong `cccd.h`. Header `hw/top/aes_regs.h` cung cấp offset và các trường bit của thanh ghi. Dùng truy cập MMIO 32 bit.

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
#include "hw/top/aes_regs.h"
#include "sw/device/lib/base/mmio.h"

static uint32_t aes_status(void) {
  return mmio_region_read32(mmio_region_from_addr(CCCD_AES_BASE),
                            AES_STATUS_REG_OFFSET);
}
```

Chờ `STATUS.IDLE` trước khi cấu hình và ghi cùng một giá trị hai lần vào `CTRL_SHADOWED`. Ghi đủ tám word cho mỗi nhóm `KEY_SHARE0` và `KEY_SHARE1`. XOR hai nhóm cho ra khóa. Chờ `STATUS.INPUT_READY` rồi ghi bốn word dữ liệu vào theo thứ tự little-endian. Ở chế độ tự động, AES bắt đầu sau khi nhận đủ bốn word. Chờ `STATUS.OUTPUT_VALID` trước khi đọc cả bốn word kết quả.

AES nhận entropy từ EDN. Firmware cần khởi tạo chuỗi entropy_src, CSRNG và EDN trước khi yêu cầu AES reseed PRNG. Khóa được nạp qua MMIO, còn giao diện nạp khóa từ key manager được để ở trạng thái không có khóa hợp lệ.

## KMAC và hệ thống entropy

Các khối được nối vào cùng bus TL-UL và dùng chung clock/reset của SoC. Địa chỉ được khai báo tại `hw/memory_map.cmake`, sinh sang RTL và `cccd.h` cho firmware.

| Khối | Địa chỉ cơ sở | Kích thước | Macro trong `cccd.h` | Header thanh ghi |
| --- | --- | --- | --- | --- |
| KMAC/SHA-3 | `0x40004000` | `0x1000` | `CCCD_KMAC_BASE` | `hw/top/kmac_regs.h` |
| Entropy source | `0x40005000` | `0x100` | `CCCD_ENTROPY_SRC_BASE` | `hw/top/entropy_src_regs.h` |
| CSRNG | `0x40006000` | `0x100` | `CCCD_CSRNG_BASE` | `hw/top/csrng_regs.h` |
| EDN | `0x40007000` | `0x80` | `CCCD_EDN_BASE` | `hw/top/edn_regs.h` |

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

Example `sha256` nhận một dòng văn bản qua UART rồi gọi `HAL_HMAC_Hash()` ở chế độ SHA-256. Driver dùng `hw/top/hmac_regs.h` để điều khiển khối HMAC của OpenTitan tại `0x40002000`.

Từ thư mục gốc của repo, build và chạy VP:

```sh
cd sw/example/sha256
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở terminal thứ hai và kết nối đến đúng PTY VP vừa in ra:

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Nhập chuỗi tại dấu nhắc `sha256>` rồi nhấn Enter. Nhấn Backspace để sửa văn bản, hoặc Enter trên dòng rỗng để băm chuỗi rỗng. Mỗi dòng tối đa 1024 byte, gồm cả byte UTF-8. Firmware giữ nguyên dấu cách và bỏ ký tự kết thúc dòng khỏi dữ liệu băm. Dòng vượt giới hạn sẽ được báo lỗi để nhập lại.

```text
sha256> abc
SHA-256 = ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
sha256>
```

Đối chiếu kết quả trên máy tính bằng `python3 -c 'import hashlib; print(hashlib.sha256(input().encode("utf-8")).hexdigest())'` rồi nhập cùng chuỗi. Thoát `miniterm` bằng `Ctrl+]`. Log đầy đủ nằm tại `build/uart0.log`.

Chạy `ctest --test-dir build --output-on-failure` từ thư mục example để kiểm tra chuỗi rỗng, UTF-8, nhiều lần băm, các độ dài quanh biên khối SHA-256 và giới hạn dòng nhập.

## Ví dụ KMAC128

Example `kmac` tính tag KMAC128 dài 32 byte bằng khối KMAC OpenTitan. Firmware dùng các driver HAL để khởi tạo `entropy_src → CSRNG → EDN → KMAC`, rồi chạy vector số 1 trong bộ ví dụ của NIST. Sau khi in `NIST KMAC128 self-test PASS`, firmware nhận từng dòng văn bản qua UART và in tag dạng hex. [Vector kiểm thử KMAC của NIST](https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Standards-and-Guidelines/documents/examples/KMAC_samples.pdf)

```sh
cd sw/example/kmac
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở terminal thứ hai và thay `N` bằng số PTY VP in ra.

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Tại `kmac>`, nhập tối đa 256 byte văn bản rồi nhấn Enter. Example dùng khóa minh họa công khai gồm các byte từ `40` đến `5f` và chuỗi tùy biến rỗng. Thử nhập `abc`, rồi `abd` để xem tag thay đổi. Mỗi tag cũng xuất hiện trong `build/uart0.log`.

```text
kmac> abc
KMAC128 = 8d86ee7dad69c94a1413222da3d1a9dcfb9757ccd5b6f4aa81086c9cc6305b0e
```

## Ví dụ entropy_src

Example `entropy_src` đọc seed trực tiếp từ phần cứng qua MMIO. Firmware đặt `RouteToSoftware = true` khi gọi `HAL_ENTROPY_SRC_Init()`. Mỗi lần đọc, `HAL_ENTROPY_SRC_ReadSeed()` đợi `INTR_STATE.ES_ENTROPY_VALID`, đọc 12 word từ cùng thanh ghi `ENTROPY_DATA` rồi xóa cờ báo dữ liệu.

```sh
cd sw/example/entropy_src
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở terminal thứ hai và thay `N` bằng số PTY VP in ra.

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Firmware tự in một dòng `Seed (384 bits)` lúc khởi động. Mỗi lần nhấn Enter tại `entropy>`, firmware đọc seed kế tiếp và in 12 word 32 bit theo thứ tự đọc thanh ghi. Log nằm trong `build/uart0.log`. Trong VP, RTL `entropy_src` xử lý các mẫu giả ngẫu nhiên do nguồn mô phỏng cung cấp.

## Ví dụ CSRNG

Example `csrng` sinh số giả ngẫu nhiên bằng CSRNG của OpenTitan. Khi khởi động, firmware cấu hình `ENTROPY_SRC` cấp seed 384 bit cho CSRNG qua phần cứng (`RouteToSoftware = false`). Firmware bật giao diện lệnh cho CPU (`EnableSoftwareApp = true`), gọi `HAL_CSRNG_Instantiate()` để khởi tạo trạng thái từ seed, rồi gọi `HAL_CSRNG_Generate()` để in block 128 bit đầu tiên.

Mở terminal ở thư mục gốc của repo rồi chạy các lệnh sau.

```sh
source ./opentitan_env.sh
cd sw/example/csrng
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở terminal thứ hai trên cùng máy và thay `N` bằng số PTY mà VP vừa in.

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Nhấn **Enter** tại `csrng>` để sinh block tiếp theo từ trạng thái hiện tại. Dòng `Random (128 bits)` gồm bốn word 32 bit theo thứ tự CPU đọc thanh ghi `GENBITS`. Nhấn riêng phím **r** để gọi `HAL_CSRNG_Reseed()`. Khi thấy `Reseeded from ENTROPY_SRC.`, nhấn **Enter** để sinh block từ trạng thái vừa cập nhật. Có thể xem lại toàn bộ đầu ra ở `build/uart0.log`.

## Ví dụ ISO 7816 contact

Example `iso7816_contact` mô phỏng CCCD ở vai trò thẻ T=0. Đầu đọc trong VP cấp
clock 3,6864 MHz và điều khiển `RST`, rồi trao đổi từng bit trên đường `I/O` bán
song công. IP phía thẻ phát ATR `3B 00` ngay cả khi Ibex còn chạy Boot ROM.
Firmware dùng HAL MMIO và lớp T=0 để xử lý `SELECT AID` cho AID demo
`F0 43 43 43 44 01` và lệnh đọc phiên bản `80 CA 00 00 01`.

```sh
cd sw/example/iso7816_contact
cmake --workflow --preset build
cmake --build --preset build --target run_vp
```

Đầu đọc tự chạy một phiên và in `ISO7816 PASS` trong terminal nếu các phản hồi
đúng. Nó kiểm tra thời điểm bắt đầu ATR, parity, mã trạng thái khi chưa chọn ứng
dụng hoặc gửi sai độ dài, rồi chọn AID và đọc phiên bản. Để chạy cùng phiên qua
Secure Boot, dùng preset sau.

```sh
cmake --workflow --preset build-secure-boot
cmake --build --preset build-secure-boot --target run_vp
```

IP phát ATR tự động. FIFO nhận giữ header T=0 đầu tiên trong lúc ROM xác minh
firmware. Software đọc/ghi qua ba thanh ghi 32 bit.

| Offset | Thanh ghi | Nội dung |
| --- | --- | --- |
| `0x00` | `STATUS` | Bit 0 phiên hoạt động, bit 1 ATR hoàn tất, bit 2 RX có dữ liệu, bit 3 TX có chỗ, bit 4 RX tràn. |
| `0x04` | `RXDATA` | Đọc và lấy một byte khỏi FIFO. Bit 31 dữ liệu hợp lệ, bit 8 lỗi parity hoặc framing, bit 7–0 là byte nhận. |
| `0x08` | `TXDATA` | Ghi byte cần phát vào bit 7–0. |

Bản demo dùng direct convention, 372 chu kỳ clock đầu đọc mỗi ETU và polling.
Khi gặp lỗi ký tự, firmware chờ đầu đọc reset phiên. Phạm vi còn lại của chuẩn
gồm PPS, T=1, cơ chế truyền lại ký tự và lớp điện của tiếp điểm vật lý.

## Ví dụ flash_ctrl

Example `flash_ctrl` chạy firmware từ bank 0 và dùng trang cuối của bank 1 tại
`0x2000f800` để thử xóa, ghi bốn word, đọc lại và so sánh. Lệnh ghi đi qua hai
cửa sổ ghi 64 byte. Sau đó example xóa lại trang và kiểm tra các word đã ghi
trở về `0xffffffff`. UART in `Flash demo PASS` khi toàn bộ thao tác thành công.

```sh
cd sw/example/flash_ctrl
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở terminal thứ hai và kết nối tới cổng PTY mà VP in ra. Thay `N` bằng số cổng.

```sh
python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw
```

Tại dấu nhắc `flash>`, nhấn Enter để chạy demo. Kết quả xuất hiện ngay trong
terminal và có thể nhấn Enter lần nữa để chạy lại. Log UART nằm ở `build/uart0.log`.

## Secure boot

Example `secure_boot` build Boot ROM và firmware UART echo đã ký. Boot ROM đọc
flash qua MMIO, tính SHA-256 bằng khối HMAC và chạy bộ xác minh ECDSA-P256 trên
OTBN. Khóa công khai nằm trong Boot ROM. Boot ROM khóa quyền ghi và xóa flash,
giới hạn vùng thực thi bằng PMP, rồi mở `EXEC` khi chữ ký hợp lệ.

```sh
cd sw/example/secure_boot
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mã Boot ROM và khóa công khai đã nằm trong `build/vp/cccd-vp`. Khi chạy, VP nạp
`build/sw/uart_echo.signed.bin` vào flash. UART in
`SECURE_BOOT_OK` trước banner của app hoặc `SECURE_BOOT_FAIL` khi từ chối image.
Có thể kiểm tra log tại `build/uart0.log` hoặc mở PTY như các example khác.
Thay mã Boot ROM hoặc khóa công khai cần build lại VP.

CMake tạo khóa thử trong `build/sw/boot-test-key.pem`. Để dùng khóa P-256 đã có,
configure với `-DCCCD_BOOT_SIGNING_KEY=/path/to/key.pem`. Giữ khóa riêng ở môi
trường build và ký. Boot ROM chỉ nhúng tọa độ khóa công khai. Nếu đã có
firmware và khóa tương ứng với Boot ROM, có thể ký từ thư mục gốc repo rồi dùng
`cccd-vp --flash` để thử image đó với cùng bản VP đã build.

```sh
python3 sw/sign_fw.py sign /path/to/key.pem firmware.bin firmware.signed.bin
```

Manifest bắt đầu tại `0x2000f800`, gồm magic, phiên bản định dạng, độ dài
firmware, offset điểm vào, và chữ ký P-256 dạng `r || s` little-endian.
Chữ ký bao phủ firmware đã căn 4 byte và 16 byte metadata. Điểm vào vẫn là
`0x20000080`. Giới hạn firmware là 62 KiB, dành trang cuối 2 KiB cho manifest.

Chạy `ctest --test-dir build --output-on-failure` từ thư mục example
`secure_boot` để kiểm tra image hợp lệ, image chưa ký, sai khóa và dữ liệu hoặc
chữ ký bị thay đổi.

Để bật secure boot cho một example khác, chẳng hạn `uart_echo`, chạy từ thư
mục example đó.

```sh
cmake --workflow --preset build-secure-boot
cmake --build --preset build-secure-boot --target run_vp
```

Preset này đặt `CCCD_SECURE_BOOT=ON`, dùng cấu hình `Release` và lưu image
cùng cấu hình CMake ở `build/secure-boot`. Log UART là
`build/secure-boot/uart0.log`. Nếu cần khóa ký riêng, chạy
`cmake --preset ninja-secure-boot -DCCCD_BOOT_SIGNING_KEY=/path/to/key.pem`
trước khi build. Profile secure boot khóa ghi/xóa flash và khởi tạo chuỗi entropy
cho OTBN, nên ứng dụng cần dùng flash ở chế độ chỉ đọc và tái sử dụng chuỗi
entropy đã khởi tạo. Bản triển khai này dùng OTP và entropy mô phỏng của VP.
Chống rollback cần một bộ đếm hoặc phiên bản tối thiểu được bảo vệ trên thiết bị.

## Ví dụ OTBN

OTBN được ánh xạ tại `0x40010000` trên TL-UL. SoC nối hai cổng entropy RND và URND
vào EDN, và nối cổng ứng dụng OTBN vào KMAC. VP dùng đáp ứng OTP mô phỏng với
giá trị scrambling cố định.

```sh
cd sw/example/otbn
cmake --workflow --preset build
cmake --build build --target run_vp
```

Mở cổng `/dev/pts/N` mà VP báo bằng
`python3 -m serial.tools.miniterm /dev/pts/N 115200 --raw`. Tại dấu nhắc
`otbn>`, nhấn Enter để xác minh vector ECDSA-P256 của OpenTitan. Nhấn `n`
để đổi một bit trong digest và kiểm tra chữ ký bị từ chối. Ibex nạp chương trình
và dữ liệu vào OTBN, rồi đọc kết quả để so sánh giá trị R.

## Ví dụ Montgomery (`modexp` + CIOS `Mul256` / ECDSA-P256)

Khối ngoại vi tại `0x4000A000` (`hw/rtl/cccd_mont.sv`, giữ song song với OTBN)
tích hợp hai động cơ số học Montgomery dùng chung một cổng TL-UL:

- **`0x000–0x1FF` (`secworks/modexp`)**: tính lũy thừa modulo $M^e \bmod N$ cho
  toán hạng độ dài thay đổi (RSA / ModExp) qua `HAL_MONT_ModExp()`.
- **`0x200–0x29F` (`hw/rtl/cccd_mont_mul256.sv`)**: bộ nhân Montgomery 256-bit
  word-serial 32-bit (CIOS, 1 bộ nhân $32 \times 32 \to 64$, thời gian hằng
  153 chu kỳ) qua `HAL_MONT_Mul256*()`, phục vụ tầng xác minh chữ ký
  `CCCD_ECDSA_P256_Verify()` (`sw/drivers/hal/src/cccd_ecdsa_p256.c`) có cùng
  định dạng dữ liệu little-endian với `sw/secure_boot.c`.

```sh
cd sw/example/montgomery
cmake --workflow --preset build
ctest --test-dir build --output-on-failure -V
```

Hoặc chạy tương tác qua `cmake --build build --target run_vp` và theo dõi
`build/uart0.log`. Self-test lúc khởi động kiểm tra các vector `modexp`, 3 phép
nhân `Mul256` trên số nguyên tố $p$ và bậc $n$ của NIST P-256, cùng xác minh
chữ ký ECDSA-P256 (cả hợp lệ lẫn lỗi 1 bit digest) trên chính vector OpenTitan
trong `sw/example/otbn/p256_vector.h`, in `MONTGOMERY PASS` khi tất cả khớp.

## Driver HAL

Driver dùng handle có trường `Instance` chứa địa chỉ IP và các hàm `HAL_*`, cùng kiểu với UART. Các API polling trả `HAL_OK`, `HAL_ERROR` hoặc `HAL_TIMEOUT`. Header công khai nằm trong `sw/drivers/hal/include/`.

| Driver | Chức năng |
| --- | --- |
| [AES](sw/drivers/hal/include/cccd_hal_aes.h) | Mã hóa và giải mã block 16 byte với khóa 128, 192 hoặc 256 bit trong ECB, CBC, CFB, OFB và CTR. Có API reseed và xóa khóa, IV và dữ liệu trong phần cứng. |
| [HMAC](sw/drivers/hal/include/cccd_hal_hmac.h) | SHA-256, SHA-384, SHA-512 và HMAC dùng các hàm băm đó |
| [KMAC](sw/drivers/hal/include/cccd_hal_kmac.h) | SHA3-224/256/384/512, SHAKE128/256 và KMAC128/256 |
| [Entropy source](sw/drivers/hal/include/cccd_hal_entropy_src.h) | Bật bộ điều hòa và chọn đường cấp seed cho CSRNG hoặc đọc seed 384 bit qua MMIO |
| [CSRNG](sw/drivers/hal/include/cccd_hal_csrng.h) | Bật CSRNG, khởi tạo, reseed, sinh dữ liệu và giải phóng instance phần mềm |
| [EDN](sw/drivers/hal/include/cccd_hal_edn.h) | Cấu hình auto-request, số block mỗi lệnh Generate và chu kỳ reseed |
| [Flash](sw/drivers/hal/include/cccd_hal_flash.h) | Khởi tạo controller, cấu hình quyền vùng dữ liệu, xóa trang 2 KiB, ghi và đọc word 32 bit qua FIFO |
| [Montgomery](sw/drivers/hal/include/cccd_hal_mont.h) | Lũy thừa modulo `HAL_MONT_ModExp()` (`modexp`) và nhân Montgomery 256-bit 153 chu kỳ `HAL_MONT_Mul256*()` (kèm [ECDSA-P256](sw/drivers/hal/include/cccd_ecdsa_p256.h)) |
| [OTBN](sw/drivers/hal/include/cccd_hal_otbn.h) | Nạp IMEM, đọc/ghi DMEM và chạy chương trình OTBN qua polling |

Để cấp entropy cho AES hoặc KMAC, khởi tạo lần lượt `HAL_ENTROPY_SRC_Init()`, `HAL_CSRNG_Init()` và `HAL_EDN_Init()` trước khi gọi hàm khởi tạo của AES hoặc KMAC.

## Mã nguồn và môi trường

- `hw/` ghép các IP OpenTitan và định nghĩa bản đồ địa chỉ dùng chung.
- `sw/device/` chứa startup, linker script và cấu hình chip. `sw/drivers/hal/` chứa các driver HAL dùng chung, gồm UART HAL trên `dif_uart`. `sw/example/` chứa các firmware mẫu.
- `vp/` chạy clock/reset, nạp Boot ROM và flash, đồng thời dùng mô hình nối tiếp `uartdpi.sv` của OpenTitan với PTY Linux và tệp log. Khi hàng đợi PTY đầy, log vẫn nhận toàn bộ đầu ra UART.
- `third_party/opentitan/` chứa RTL, UART DPI, UART DIF và định nghĩa thanh ghi đã sinh. Xem phiên bản nguồn và giấy phép trong [README của phần OpenTitan](third_party/opentitan/README.md).
- `cmake/` cấu hình VP và LLVM cho firmware RV32. `sw/bin_to_vmem.py` chuyển Boot ROM nhị phân thành VMEM.

Khi công cụ nằm ở thư mục riêng, thêm các thư mục `bin/` vào `PATH` trước khi chạy workflow. Bạn cũng có thể lưu đường dẫn công cụ vào cấu hình CMake của example.

```sh
cmake --preset ninja \
  -Dverilator_DIR=/path/to/verilator/share/verilator \
  -DRISCV_TOOLCHAIN_ROOT=/path/to/llvm
```

Nếu dùng `source opentitan_env.sh` trước khi build, CMake ưu tiên bản cài tại `VERILATOR_ROOT` và cập nhật đường dẫn Verilator đã lưu trong cache. Giá trị này có thể trỏ tới thư mục cài đặt hoặc thư mục `share/verilator`.

Khi chọn Verilator qua `PATH` mà chưa đặt `VERILATOR_ROOT`, có thể cập nhật cache bằng:

```sh
vp_verilator_root=$(verilator --getenv VERILATOR_ROOT)
cmake --preset ninja \
  -Dverilator_DIR="$vp_verilator_root" \
  -DVERILATOR_ROOT="$vp_verilator_root" \
  -U VERILATOR_BIN
cmake --workflow --preset build
```
