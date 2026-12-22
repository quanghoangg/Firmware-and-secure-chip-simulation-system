# Đặc tả Yêu cầu & Kiến trúc Luồng Khởi động An toàn (Boot Flow Requirement & Specification)

- **Dự án**: RISC-V Crypto Core / Chip Bảo mật CCCD (Phase 1)
- **Phiên bản**: `v0.1-draft`
- **Ngày lập**: `22/12/2026`
- **Bên soạn thảo**: Team SW — FPT Telecom (FTEL)
- **Bên tiếp nhận**: Team HW — FETEL@HCMUS (đầu vào cho Gói 2: *Bus OBI & Secure Boot*, hạn đề xuất `12/02/2027`, và hồ sơ *Security Dossier* cho Ban Cơ yếu)
- **Cơ sở tham chiếu**: [vp/boot_rom/](../vp/boot_rom/), [soc/soc_config.json](../soc/soc_config.json), [sw/tools/sign_fw.py](../sw/tools/sign_fw.py)

---

## 1. Mục tiêu & Phạm vi

Tài liệu này đặc tả toàn bộ yêu cầu chức năng, yêu cầu phần cứng, giao thức nạp, cấu trúc ảnh firmware và cơ chế bảo mật cho **Luồng khởi động từ Mask ROM sang eFlash (`ROM → eFlash Boot Flow`)** của chip bảo mật CCCD.

### 1.1. Phân định ranh giới trách nhiệm (FTEL SW ↔ HCMUS HW)

| Hạng mục | Bên sở hữu | Sản phẩm bàn giao |
|---|---|---|
| Mã nguồn **Boot ROM** (C/ASM), trình ký firmware (`sign_fw.py`), trình nạp (`flash_uart.py`) | **Team SW FTEL** | `boot_rom.bin`, `boot_rom.vmem`, bộ firmware mẫu hợp lệ / lỗi phục vụ kiểm thử QG-2 & QG-3 |
| **Mask ROM** macro & nạp ảnh ROM khi tổng hợp/tapeout | **Team HW HCMUS** | Macro ROM chỉ đọc/thực thi (16 KB), reset vector cứng về `0x0004_0000` |
| **eFlash** macro + **eFlash Controller** (khóa RO, cổng `EXEC`, xóa/ghi) | **Team HW HCMUS** | RTL + Register Map `FLASH_CTRL` v1.0 |
| Khối **`BOOT_CTRL`** & nguồn trạng thái **Lifecycle (`DEV`/`PROD`)** | **Team HW HCMUS** | RTL + Register Map `BOOT_CTRL` v1.0 |
| Các IP mật mã dùng trong Boot: **SHA-256**, **CIOS Montgomery**, **TRNG Dual-RO + PRNG** | **Team HW HCMUS** | RTL + Register Map v1.0 (Gói 1) |
| Hạ tầng bảo vệ: **Lockstep (DCLS)**, **Bus SECDED (39,32)**, **PMP**, **Alert Handler & Zeroization** | **Team HW HCMUS** | RTL + cơ chế leo thang cảnh báo & xóa nóng (Gói 2–3) |
| **UART0** (nạp DEV) & **UART1** (log DEV) | **Team HW HCMUS** | RTL UART + cô lập/tắt ở trạng thái `PROD` |

---

## 2. Bản đồ Bộ nhớ & Tham số Hệ thống

Giữ nguyên 100% cấu trúc bộ nhớ đơn phân vùng (single-slot) và tương thích hoàn toàn với [soc/soc_config.json](../soc/soc_config.json), linker script [sw/arch/ld/flash.ld.in](../sw/arch/ld/flash.ld.in) và công cụ ký [sw/tools/sign_fw.py](../sw/tools/sign_fw.py).

| Vùng nhớ / Tham số | Địa chỉ cơ sở (Base) | Kích thước / Giá trị | Quyền truy cập sau Boot | Ghi chú |
|---|---|---|---|---|
| **Mask ROM** | `0x0004_0000` | `16 KB` (`0x0000_4000`) | `R + X` (cấm ghi cứng bằng HW) | Reset vector cố định tại `0x0004_0000`. Ghi vào ROM phải trả bus error + phát Alert. |
| **SRAM** | `0x1000_0000` | `16 KB` (`0x0000_4000`) | `R + W` (cấm `X` qua PMP) | Boot ROM dùng vùng stack/tạm rồi xóa sạch (`scrub`) trước khi nhảy sang eFlash. |
| **eFlash** | `0x2000_0000` | `64 KB` (`0x0001_0000`) | `R + X` cho vùng ảnh đã ký; `R` cho phần còn lại (khóa RO) | 2 bank × 32 KB; kích thước trang `PAGE_SIZE = 2 KB` (`0x0800`). |
| **Flash Entry Point** | `0x2000_0080` | `entry_offset = 0x0080` | `R + X` | Vector table ở `0x2000_0000..0x2000_007F`; mã khởi động firmware bắt đầu tại `0x2000_0080`. |
| **Manifest Page** | `0x2000_F800` | `2 KB` (trang cuối eFlash) | `R` (khóa cấm ghi/xóa trước khi nhảy) | Chứa **Manifest v1** tại `0xF800` và **Verified Record** tại `0xF880`. |
| **System Clock** | — | `30 MHz` (chip thật) | — | VP hiện tại dùng `7,3728 MHz`; toàn bộ tham số thời gian dùng macro `CCCD_CLOCK_HZ`. |
| **UART Baud (DEV)** | — | `115200 bps` | Chỉ hoạt động ở `DEV` | `UART0`: nạp bootloader; `UART1`: console log boot. |

> **Quy tắc mở rộng khi chốt macro eFlash thật**: Nếu macro eFlash cuối cùng (chốt trong Gói 4) có dung lượng hoặc kích thước trang khác `64 KB / 2 KB`, vị trí Manifest luôn tuân theo công thức `MANIFEST_OFFSET = FLASH_SIZE - FLASH_PAGE_SIZE`, và `VERIFIED_RECORD_OFFSET = MANIFEST_OFFSET + 0x80`. Mọi định nghĩa được đồng bộ tự động qua [soc/sync_soc_config.py](../soc/sync_soc_config.py).

### 2.1. Bố cục eFlash (Single-Slot 64 KB)

```text
0x2000_0000 +---------------------------------------------------+
            | Vector Table (.vectors)           [0x0000..0x007F] |
0x2000_0080 +---------------------------------------------------+
            | Firmware Code & Read-only Data    [0x0080..image_bytes-1]
            | (PMP Locked TOR: R + X)                           |
            +---------------------------------------------------+
            | Unused Flash (0xFF padding)                       |
            | (PMP Locked TOR: R only)                          |
0x2000_F800 +---------------------------------------------------+ <-- Manifest Page (2 KB)
            | Manifest v1 (80 bytes)            [0xF800..0xF84F] |
            | Reserved / 0xFF padding           [0xF850..0xF87F] |
0x2000_F880 +---------------------------------------------------+
            | Verified Record (56 bytes)        [0xF880..0xF8B7] |
            | Reserved / 0xFF padding           [0xF8B8..0xFFFF] |
0x2000_FFFF +---------------------------------------------------+
```

---

## 3. Root of Trust, Cấu trúc Manifest & Verified Record

### 3.1. Root of Trust (Thuật toán & Lưu trữ Khóa Gốc)

- **Thuật toán ký số**: **ECDSA trên đường cong NIST P-256 (`prime256v1`)** kết hợp hàm băm **SHA-256** (FIPS 180-4, FIPS 186-5).
- **Khóa công khai gốc (`Root Public Key`)**:
  - Nhúng cứng trực tiếp trong **Mask ROM** dưới dạng hai mảng 8 word 32-bit little-endian (`kBootPublicX[8]`, `kBootPublicY[8]`, tổng 64 byte tọa độ không nén, khớp định dạng [vp/boot_key.h](../vp/boot_key.h)).
  - Sinh tự động từ khóa ký bằng `python3 sw/tools/sign_fw.py public-key <key.pem> boot_key.h`.
- **Ràng buộc an toàn vận hành (Security Note cho Ban Cơ yếu)**:
  - Do khóa công khai cố định trong Mask ROM (không xoay/thu hồi được sau tapeout), khóa riêng tương ứng **bắt buộc** quản lý trong HSM / quy trình Key Ceremony tách biệt hoàn toàn giữa bản `DEV` (`sw/boot_dev_key.pem`) và bản `PROD` trước khi đóng băng ảnh Mask ROM.
  - Ở phiên bản chip tiếp theo (nếu cần thu hồi khóa), kiến trúc có thể mở rộng lưu 2–4 hash khóa công khai trong OTP/eFuse mà không thay đổi luồng xác thực chính.

### 3.2. Cấu trúc Manifest v1 (`0x2000_F800`, 80 byte)

Giữ nguyên 100% tương thích nhị phân với [sw/tools/sign_fw.py](../sw/tools/sign_fw.py) và `manifest_t` trong [vp/boot_rom/secure_boot.c](../vp/boot_rom/secure_boot.c#L39-L49):

| Offset | Trường | Kiểu | Kích thước | Giá trị / Ràng buộc kiểm tra |
|---|---|---|---|---|
| `0x00` | `magic` | `uint32_t` (LE) | 4 B | Bắt buộc `0x44434343` (`"CCCD"`). |
| `0x04` | `format` | `uint32_t` (LE) | 4 B | Bắt buộc `0x00000001` (Manifest v1). |
| `0x08` | `image_bytes` | `uint32_t` (LE) | 4 B | Chia hết cho 4; `entry_offset + 4 <= image_bytes <= manifest_offset`. |
| `0x0C` | `entry_offset` | `uint32_t` (LE) | 4 B | Bắt buộc bằng `0x0000_0080`. |
| `0x10` | `r[8]` | `uint32_t[8]` (LE) | 32 B | Thành phần chữ ký ECDSA `r`, thỏa `1 <= r < n` (`n` là bậc đường cong P-256). |
| `0x30` | `s[8]` | `uint32_t[8]` (LE) | 32 B | Thành phần chữ ký ECDSA `s`, thỏa `1 <= s < n`. |

- **Miền dữ liệu được băm & ký (`Signed Payload`)**:
  $$\text{digest} = \text{SHA-256}\Big(\text{eFlash}[0 \dots \text{image\_bytes}-1] \;\|\; \text{manifest}[0\text{x}00 \dots 0\text{x}0\text{F}]\Big)$$
  *(Toàn bộ ảnh firmware theo byte từ `0x2000_0000`, nối tiếp 16 byte header `magic || format || image_bytes || entry_offset`.)*

### 3.3. Cấu trúc Verified Record (`0x2000_F880`, 56 byte — Nâng cấp cho Fast Boot an toàn)

Nâng cấp từ cờ `"VERIFIED"` 8 byte hiện tại của VP thành **Verified Record 56 byte** (căn lề 8 byte phù hợp cửa sổ ghi eFlash), lưu kèm digest SHA-256 đã được ECDSA xác thực để mỗi lần khởi động lại vẫn kiểm tra toàn vẹn ảnh firmware trong ~1–2 ms:

| Offset (từ `0xF880`) | Trường | Kiểu | Kích thước | Giá trị / Ràng buộc |
|---|---|---|---|---|
| `0x00` | `magic0` | `uint32_t` (LE) | 4 B | `0x56455249` (`"VERI"`). |
| `0x04` | `magic1` | `uint32_t` (LE) | 4 B | `0x46494544` (`"FIED"`). |
| `0x08` | `format` | `uint32_t` (LE) | 4 B | `0x00000001`. |
| `0x0C` | `image_bytes` | `uint32_t` (LE) | 4 B | Bản sao `manifest.image_bytes` để đối chiếu chéo. |
| `0x10` | `digest[8]` | `uint32_t[8]` (LE) | 32 B | Giá trị `SHA-256` đã vượt qua bước xác thực ECDSA-P256 ở lần boot đầu. |
| `0x30` | `inv_magic0` | `uint32_t` (LE) | 4 B | Bitwise NOT của `magic0`: `0xA9BAADB6` (chống trạng thái xóa/lỗi bit đơn). |
| `0x34` | `crc32` | `uint32_t` (LE) | 4 B | CRC-32 (IEEE 802.3, poly `0xEDB88320`) tính trên 52 byte đầu (`0x00..0x33`). |

> **Tính tự động hủy hiệu lực**: Khi nạp lại firmware mới ở chế độ `DEV`, lệnh `ERASE_PAGE` vào trang Manifest (`0xF800`) tự động xóa toàn bộ Verified Record về `0xFF`, buộc lần reset kế tiếp chạy lại xác thực **Cold Boot (Full ECDSA-P256)**.

---

## 4. Trạng thái Vòng đời Chip (Lifecycle) & Chế độ Nạp

Trạng thái vòng đời được phần cứng cung cấp qua thanh ghi `BOOT_CTRL.LIFECYCLE` từ nguồn khóa 1 chiều (OTP / eFuse / trang eFlash OTP khóa cứng), sử dụng **mã hóa đa bit có khoảng cách Hamming lớn**:

| Trạng thái | Mã `BOOT_CTRL.LIFECYCLE` | Hành vi Boot ROM & Phần cứng |
|---|---|---|
| **`DEV`** *(Test / Bring-up / Nạp nhà máy)* | `0x5A5A_5A5A` | Cho phép vào **UART0 Bootloader v1** khi `BOOT_CTRL.STATUS.BOOT_MODE == 1` hoặc Flash trống (`*(0x2000_0080) == 0xFFFFFFFF`). Cho phép xuất log trạng thái trên **UART1**. |
| **`PROD`** *(Sản xuất / Xuất xưởng)* | `0xA5A5_A5A5` | **Bỏ qua hoàn toàn** chân `boot_mode_i`. **Cấm tuyệt đối** vào UART0 Bootloader. **Tắt hoàn toàn** xuất log trên UART1. Flash trống bị coi là **lỗi nghiêm trọng (Fail-Closed + Alert)**. Khóa cứng JTAG/Debug ở mức phần cứng. |
| **Bất kỳ giá trị nào khác** | Khác 2 mã trên | Coi là **lỗi phần cứng / tấn công glitch vào Lifecycle** → kích hoạt ngay **Fatal Fault (Alert + Zeroization + Halt)**. |

### 4.1. Giao thức UART0 Bootloader v1 (chỉ hiệu lực ở `DEV`)

Giữ nguyên 100% giao thức nhị phân hiện có trong [vp/boot_rom/uart_boot.c](../vp/boot_rom/uart_boot.c) và [sw/tools/flash_uart.py](../sw/tools/flash_uart.py):

- **Khung yêu cầu (Host → Chip)**: `Magic("CCCD", 4B)` + `Header(12B: cmd[1B], rsvd[3B]=0, addr[4B LE], len[4B LE])` + `Payload(0..256B)` + `CRC32(4B LE trên Header || Payload)`.
- **Khung phản hồi (Chip → Host)**: `"RSP!"(4B)` + `status(1B)` + `cmd(1B)` + `0x0000(2B)` + `info(4B LE)`.
- **Các lệnh hỗ trợ**: `0x01 SYNC` (trả `page_size << 16 | num_pages`), `0x02 ERASE_PAGE`, `0x03 WRITE_CHUNK` (tối đa 256 B, căn lề 4 B), `0x04 BOOT` (khóa Flash về read-only, đóng UART0, in thông báo chờ reset và dừng an toàn).
- **Lưu ý an toàn**: Sau `kCmdBoot`, Boot ROM **không nhảy trực tiếp vào Flash** mà dừng ở `boot_halt()`, bắt buộc thực hiện reset sạch để đi lại toàn bộ quy trình xác thực Secure Boot từ đầu.

---

## 5. Luồng Khởi động Chi tiết (Boot Flow State Machine)

```mermaid
flowchart TD
    RST["Reset / POR (PC = 0x0004_0000)"] --> INIT["1. Khởi tạo CPU, Stack, eFlash Ctrl, kiểm tra HW Lockstep/Bus"]
    INIT --> LC{"2. Đọc BOOT_CTRL.LIFECYCLE (đa bit)"}
    LC -->|"Giá trị bất hợp lệ"| FAIL["FATAL FAIL: Scrub SRAM/Crypto -> Lock Flash RO & EXEC=0 -> Assert FATAL_FAULT (Alert + Zeroize) -> Halt tới POR"]
    LC -->|"DEV (0x5A5A5A5A)"| DEV_CHK{"boot_mode_i == 1 HOẶC Flash trống?"}
    DEV_CHK -->|"Có"| UART["3a. Chạy UART0 Bootloader v1 -> Xong dừng chờ Reset"]
    DEV_CHK -->|"Không"| HDR["4. Đọc & kiểm tra Manifest v1 (0xF800) + lấy Random Jitter"]
    LC -->|"PROD (0xA5A5A5A5)"| PROD_CHK{"Flash trống?"}
    PROD_CHK -->|"Có"| FAIL
    PROD_CHK -->|"Không"| HDR

    HDR -->|"Header sai"| FAIL
    HDR -->|"Header hợp lệ"| VR_CHK{"5. Kiểm tra Verified Record (0xF880): magic, inv_magic, crc32, image_bytes"}

    VR_CHK -->|"Hợp lệ (Fast Boot)"| FAST_SHA["6a. Tính HW SHA-256 toàn ảnh + header (~1-2 ms)"]
    FAST_SHA --> FAST_CMP{"So sánh constant-time digest == record.digest (kiểm tra kép)"}
    FAST_CMP -->|"Khớp"| LOCK["7. Khóa eFlash RO + Cấu hình & khóa PMP + Đọc kiểm tra lại"]
    FAST_CMP -->|"Không khớp (nghi sửa Flash)"| FAIL

    VR_CHK -->|"Chưa có / Không hợp lệ (Cold Boot)"| COLD_SHA["6b. Tính HW SHA-256 toàn ảnh + header + Lấy entropy TRNG/PRNG"]
    COLD_SHA --> ECDSA["Xác thực ECDSA-P256 bằng HW CIOS (blinding + Jacobian lambda + jitter)"]
    ECDSA -->|"Chữ ký sai"| FAIL
    ECDSA -->|"Chữ ký đúng (kiểm tra kép)"| WR_VR["Ghi Verified Record (56B) vào 0xF880 & đọc kiểm tra lại"]
    WR_VR -->|"Lỗi ghi"| FAIL
    WR_VR -->|"Thành công"| LOCK

    LOCK -->|"Lỗi khóa / readback sai"| FAIL
    LOCK -->|"Khóa sạch"| HANDOFF["8. Scrub SRAM & Crypto -> Bật FLASH_EXEC_EN -> Ghi BOOT_CTRL.LOCK -> fence.i -> Kiểm tra kép -> Nhảy 0x2000_0080"]
```

### 5.1. Mô tả chi tiết từng giai đoạn

1. **Giai đoạn 1 — Khởi tạo tối thiểu (Reset → C Entry)**:
   - CPU khởi động tại `0x0004_0000`, tắt toàn bộ ngắt (`mie = 0`), trỏ `mtvec` về trình xử lý lỗi nghiêm trọng (`boot_fatal_trap`), khởi tạo `sp` ở đỉnh SRAM, xóa `.bss` và nạp `.data`.
   - Khởi tạo eFlash Controller (`boot_flash_init()`) ở chế độ **chỉ đọc mặc định** (`RD_EN = true`, `PROG_EN = false`, `ERASE_EN = false`, `EXEC_EN = false`).
   - Đọc kiểm tra trạng thái lỗi từ reset trước (nếu có fault lock chưa xóa).
2. **Giai đoạn 2 — Đọc & phân nhánh Lifecycle**:
   - Đọc `BOOT_CTRL.LIFECYCLE` **2 lần độc lập** kèm khoảng trễ nhỏ; nếu hai lần đọc khác nhau hoặc không khớp `DEV`/`PROD` → nhảy ngay `boot_fatal()`.
   - Ở `PROD`: cấm tuyệt đối mọi thao tác khởi tạo/truyền trên `UART0` và `UART1`.
3. **Giai đoạn 3 — Chế độ nạp (chỉ `DEV`)**:
   - Khi `LIFECYCLE == DEV` và (`boot_mode_i == 1` hoặc word tại `0x2000_0080 == 0xFFFFFFFF`), mở quyền ghi/xóa eFlash, chạy `uart_boot_load()`, sau đó khóa về read-only và dừng chờ reset.
4. **Giai đoạn 4 — Kiểm tra cấu trúc Manifest (`0xF800`)**:
   - Kiểm tra `magic == "CCCD"`, `format == 1`, `entry_offset == 0x80`, `image_bytes` chia hết cho 4 và nằm trong `[0x84, 0xF800]`.
   - Mọi sai lệch → `boot_fatal()`.
5. **Giai đoạn 5 & 6a — Nhánh Fast Boot (Các lần reset tiếp theo)**:
   - Kiểm tra Verified Record tại `0xF880`: `magic0 == "VERI"`, `magic1 == "FIED"`, `inv_magic0 == ~magic0`, `format == 1`, `record.image_bytes == manifest.image_bytes`, và `CRC32` khớp.
   - Băm lại toàn bộ `eFlash[0..image_bytes-1] || manifest[0..15]` bằng khối **HW SHA-256**.
   - So sánh **constant-time** 256-bit `computed_digest` với `record.digest` bằng hai lượt kiểm tra độc lập trả về `hardened_bool_t`.
   - Nếu sai lệch bất kỳ bit nào (nghi can thiệp eFlash hoặc hỏng dữ liệu) → **`boot_fatal()`** (không tự ý fallback sang chạy firmware).
   - Ở chế độ `DEV`, ghi log `SECURE_BOOT_FAST_OK (<cycles>, <ms>)` lên `UART1`.
6. **Giai đoạn 5 & 6b — Nhánh Cold Boot (Lần khởi động đầu tiên sau khi nạp)**:
   - Kiểm tra `1 <= r < n` và `1 <= s < n`.
   - Tính `digest = SHA-256(firmware || manifest_header)` bằng **HW SHA-256**.
   - Lấy số ngẫu nhiên từ **TRNG Dual-RO + PRNG** (đã qua online health test) để sinh: (i) tọa độ ngẫu nhiên Jacobian $\lambda$ cho phép nhân điểm ECC, (ii) hạt giống blinding cho khối CIOS Montgomery, (iii) random jitter cho các điểm kiểm tra trọng yếu.
   - Chạy `boot_ecdsa_p256_verify()` tăng tốc bằng **HW CIOS Montgomery** (constant-time).
   - Chỉ khi kết quả xác thực là `kHardenedBoolTrue` (kiểm tra kép): tạm mở quyền `ProgramOnly` (không mở `Erase`), ghi **Verified Record (56 byte)** vào `0xF880`, đọc kiểm tra lại từng word.
   - Ở chế độ `DEV`, ghi log `SECURE_BOOT_OK (<cycles>, <ms>)` lên `UART1`.
7. **Giai đoạn 7 — Khóa bảo vệ bộ nhớ & thực thi (Bắt buộc cho cả Cold & Fast Boot)**:
   - **Khóa eFlash**: Cấu hình Region 0 (ưu tiên cao nhất) thành `RD_EN = true, PROG_EN = false, ERASE_EN = false` trên toàn bộ eFlash; ghi khóa `REGION_CFG_REGWEN[0] = 0` và `BANK_CFG_REGWEN = 0`; **đọc lại toàn bộ các thanh ghi vừa ghi** để xác nhận không bị glitch bỏ qua.
   - **Khóa PMP (RISC-V Physical Memory Protection)**:
     - Entry 0..1 (TOR, Locked `L=1`): `[0x2000_0000, 0x2000_0000 + image_bytes)` → **`R + X`** (cấm ghi).
     - Entry 2 (TOR, Locked `L=1`): `[0x2000_0000 + image_bytes, 0x2001_0000)` → **`R` only** (cấm thực thi vùng trống & trang Manifest).
     - Entry 3 (Locked `L=1`, nếu đủ slot PMP): SRAM `[0x1000_0000, 0x1000_4000)` → **`R + W`** (cấm thực thi mã trên SRAM — chống code injection).
     - Đọc lại `pmpcfg0` (và `pmpaddr*`) để xác nhận bit Lock đã được chốt.
8. **Giai đoạn 8 — Dọn dẹp, Khóa Boot & Chuyển giao điều khiển (Handoff)**:
   - Xóa sạch toàn bộ biến nhạy cảm trên stack/SRAM (`digest`, `rand_words`, `sig_r`, `sig_s`, toàn bộ vùng RAM làm việc của Boot ROM) và phát lệnh xóa nóng (`clear/zeroize`) tới các khối SHA-256, CIOS Montgomery, PRNG (đưa về trạng thái sạch cho firmware ứng dụng).
   - Chèn random jitter ngắn → kiểm tra kép tất cả cờ `hardened_bool_t` (`verify_ok`, `flash_locked`, `pmp_locked`).
   - Bật `BOOT_CTRL.FLASH_EXEC_EN = 0x9696_9696`, sau đó ghi khóa 1 chiều `BOOT_CTRL.LOCK = 0x6969_6969` (đọc kiểm tra `STATUS.BOOT_LOCKED == 1`).
   - Thực thi `fence.i` và nhảy sang `0x2000_0080` (`CCCD_FLASH_ENTRY`).

---

## 6. Yêu cầu Chống Tấn công Lỗi (FI/Glitch) & Chính sách Xử lý Lỗi

### 6.1. Biện pháp phòng thủ ở mức phần mềm Boot ROM

1. **Biến logic đa bit (`hardened_bool_t`)**: Mọi quyết định bảo mật không dùng `bool` (`0/1`), mà dùng cặp giá trị có khoảng cách Hamming = 32 bit:
   - `kHardenedBoolTrue  = 0x739A5C63u`
   - `kHardenedBoolFalse = 0x8C65A39Cu`
2. **Kiểm tra kép & đường rẽ không đối xứng**: Tại các điểm quyết định nhạy cảm (Lifecycle, kết quả SHA-256 / ECDSA, khóa Flash, khóa PMP, trước khi bật `FLASH_EXEC_EN`), thực hiện kiểm tra 2 lần cách nhau bởi random jitter (`if (ok != kHardenedBoolTrue) boot_fatal(); ... if (ok == kHardenedBoolFalse) boot_fatal();`).
3. **Random Jitter & Constant-time**:
   - Chèn độ trễ ngẫu nhiên (0..255 chu kỳ từ TRNG/PRNG) trước các mốc rẽ nhánh quan trọng để làm lệch pha tấn công voltage/clock/EM glitch.
   - Mọi hàm so sánh digest/scalar (`u256_equal`, `u256_is_zero`) chạy thời gian hằng, không thoát sớm.
4. **Trap Handler an toàn**: Bất kỳ ngoại lệ nào xảy ra trong Boot ROM (bus error, illegal instruction, PMP fault, ECC error) đều đi thẳng vào `boot_fatal()`, không bao giờ quay lại tiếp tục luồng boot.

### 6.2. Quy trình xử lý khi Boot lỗi (`boot_fatal()`)

Khi phát hiện chữ ký sai, sửa đổi eFlash, Manifest hỏng, lỗi đọc lại khóa, Lifecycle bất hợp lệ hoặc glitch:

1. Khóa ngay eFlash về Read-Only và đảm bảo `BOOT_CTRL.FLASH_EXEC_EN = 0`, ghi `BOOT_CTRL.LOCK` để cấm vĩnh viễn việc thực thi Flash cho tới lần POR kế tiếp.
2. Xóa sạch toàn bộ biến nhạy cảm trên SRAM và phát lệnh xóa thanh ghi cho SHA-256, CIOS Montgomery, PRNG.
3. Nếu đang ở `DEV`: in `SECURE_BOOT_FAIL (<cycles>, <ms>)` trên `UART1` (ở `PROD`: **không in gì**).
4. Ghi mã kích hoạt vào **`BOOT_CTRL.FATAL_FAULT = 0xDEAD_FA17`** để báo **Alert Handler phần cứng** leo thang cảnh báo và thực hiện **Zeroization phần cứng**.
5. Vào vòng lặp dừng vô hạn chống nhảy thoát (`for (;;) { __asm__ volatile("wfi"); }`).

---

## 7. Yêu cầu Phần cứng Giao Team HW HCMUS (Gói 1 & Gói 2)

### 7.1. Đặc tả thanh ghi `BOOT_CTRL` đề xuất (Base `0x4000_C000`, aperture `0x100`)

| Offset | Tên thanh ghi | Truy cập | Reset | Mô tả |
|---|---|---|---|---|
| `0x00` | `STATUS` | RO | — | `[0]`: `BOOT_MODE` (chân `boot_mode_i`, bị HW che về `0` khi ở `PROD`); `[1]`: `BOOT_LOCKED` (`1` sau khi ghi `LOCK`); `[4:2]`: `RESET_CAUSE` (POR / WDT / Alert / SW). |
| `0x04` | `LIFECYCLE` | RO | Fuse/OTP | Mã đa bit từ OTP/eFlash khóa 1 chiều: `0x5A5A_5A5A` (`DEV`), `0xA5A5_A5A5` (`PROD`). |
| `0x08` | `LOCK` | WO (RW1S) | `0` | Ghi `0x6969_6969` để chốt khóa 1 chiều đến khi POR: khóa thanh ghi `FLASH_EXEC_EN`, khóa cấu hình boot, vô hiệu hóa UART0 bootloader. Ghi giá trị khác bỏ qua hoặc báo lỗi. |
| `0x0C` | `FLASH_EXEC_EN` | RW (khóa bởi `LOCK`) | `0` | Chỉ cho phép CPU fetch lệnh từ eFlash khi bằng `0x9696_9696`. Mọi giá trị khác đều chặn fetch (trả bus error). Tự khóa khi `LOCK` đã kích hoạt. |
| `0x10` | `FATAL_FAULT` | WO | `0` | Ghi `0xDEAD_FA17` để phát tín hiệu **Fatal Alert** tới Alert Handler, kích hoạt **Zeroization phần cứng** (xóa SRAM/crypto) và buộc `FLASH_EXEC_EN = 0` đến khi POR. |
| `0x14` | `BOOT_STAGE` | RW (tùy chọn) | `0` | Ghi mã bước boot hiện tại phục vụ debug/đo kiểm ở `DEV` (bị che hoặc vô hiệu đọc ngoài ở `PROD`). |

### 7.2. Yêu cầu đối với các khối phần cứng khác

1. **CPU & Bus (`Ibex DCLS` / `CV32E40S`, `OBI + SECDED (39,32)`)**:
   - **Lockstep (DCLS)** và kiểm tra **SECDED (39,32)** phải **hoạt động ngay từ chu kỳ 0 sau reset** (bao gồm toàn bộ thời gian chạy Boot ROM).
   - Lệch lockstep hoặc lỗi ECC 2-bit phải leo thang ngay tới **Alert Handler → Zeroization + Reset/Halt**, không cho CPU tiếp tục chạy.
   - Hỗ trợ **PMP** tối thiểu **4 vùng độc lập** (khuyến nghị 8 vùng), hỗ trợ chế độ `TOR` và bit khóa `L=1` áp dụng cho cả Machine Mode (`M-mode`), cùng bộ đếm `mcycle`/`mcycleh` mở sẵn sau reset (tương thích cả Ibex DCLS lẫn CV32E40S).
2. **eFlash Controller**:
   - Sau reset: mặc định `EXEC = 0`, `PROG_EN = 0`, `ERASE_EN = 0`.
   - Hỗ trợ khóa quyền đọc-chỉ (`RO`) cho toàn bộ eFlash (hoặc theo vùng ưu tiên cao nhất) với bit khóa không thể mở lại cho tới reset (`REGWEN = 0`).
   - Cung cấp thanh ghi kiểm tra trạng thái sẵn sàng/lỗi (`INITIALIZED`, `DONE`, `ERR`), và giao diện nạp ảnh Flash sạch trên mô phỏng VP (không phụ thuộc đường dẫn nội bộ OpenTitan).
3. **Các khối Mật mã (Gói 1)**:
   - **SHA-256**: hỗ trợ stream dữ liệu byte/word, ngắt hoặc cờ polling `DONE`/`ERR`, có lệnh `CLEAR/ZEROIZE` xóa trạng thái nội bộ.
   - **TRNG Dual-RO + PRNG**: khởi chạy được ngay trong Boot ROM (không cần firmware cấu hình phức tạp), tích hợp **Online Health Test** (trả cờ lỗi nếu entropy hỏng để Boot ROM đi vào `boot_fatal()`).
   - **CIOS Montgomery**: chạy constant-time, hỗ trợ phép nhân Montgomery 256-bit cho đường cong P-256, nhận hạt giống blinding và có lệnh `ZEROIZE` xóa toán hạng/kết quả trung gian.
4. **Hiệu năng & Ngân sách thời gian (NFC Contactless)**:
   - Tại xung nhịp hệ thống **`30 MHz`**:
     - **Fast Boot** (xác thực Verified Record + HW SHA-256 64 KB + khóa Flash/PMP) mục tiêu **`≤ 5 ms`** (đảm bảo đáp ứng thời gian khởi động trường RF ISO 14443A).
     - **Cold Boot** (Full ECDSA-P256 lần đầu sau nạp) mục tiêu **`≤ 150 ms`**.

---

## 8. Ma trận Kiểm chứng & Tiêu chí Nghiệm thu (QG-2 & QG-3)

Các ca kiểm thử bắt buộc để đạt cổng **QG-2 (`19/03/2027`)** và **QG-3 (`02/04/2027`)**:

| Mã Test | Hạng mục | Kịch bản kiểm thử | Kết quả kỳ vọng | Cổng |
|---|---|---|---|---|
| `TC-BOOT-01` | Cold Boot hợp lệ | Nạp firmware ký đúng (chưa có Verified Record), reset chip. | Xác thực ECDSA-P256 pass, ghi Verified Record `0xF880`, khóa Flash RO + PMP + `BOOT_CTRL.LOCK`, nhảy vào `0x2000_0080` chạy firmware. | QG-2 |
| `TC-BOOT-02` | Fast Boot hợp lệ | Reset lần 2 trở đi sau `TC-BOOT-01`. | Đọc Verified Record hợp lệ, chạy HW SHA-256 khớp digest, khóa Flash RO + PMP + `LOCK`, nhảy firmware (`≤ 5 ms` @ 30 MHz). | QG-2 |
| `TC-BOOT-03` | Chữ ký ECDSA sai | Sửa 1 bit trong `r` hoặc `s` của Manifest, reset. | ECDSA fail → xóa SRAM/crypto → `FLASH_EXEC_EN = 0` → kích hoạt `FATAL_FAULT` (Alert + Zeroize) → dừng hẳn, **không nhảy vào Flash**. | QG-2 |
| `TC-BOOT-04` | Sửa 1 bit eFlash sau khi đã Verified | Sau `TC-BOOT-01` (đã có Verified Record), sửa 1 bit bất kỳ trong vùng firmware trên eFlash, reset. | Fast Boot phát hiện `SHA-256 != record.digest` → kích hoạt `FATAL_FAULT`, **không chạy firmware**. | QG-2 |
| `TC-BOOT-05` | Manifest hỏng / tràn vùng | Thử `magic` sai, `format != 1`, `entry_offset != 0x80`, `image_bytes > 0xF800` hoặc không chia hết cho 4. | Bị chặn ngay ở bước kiểm tra Header → `FATAL_FAULT`. | QG-2 |
| `TC-BOOT-06` | Nạp lại qua UART0 ở `DEV` | `LIFECYCLE = DEV`, `boot_mode_i = 1` (hoặc Flash trống) → nạp ảnh mới bằng `flash_uart.py` → reset. | `ERASE_PAGE(0xF800)` xóa Verified Record cũ → reset kế tiếp chạy lại Cold Boot ECDSA thành công. | QG-2 |
| `TC-BOOT-07` | Khóa nạp & log ở `PROD` | `LIFECYCLE = PROD`, kéo `boot_mode_i = 1` (và thử cả trường hợp Flash trống). | Không vào UART0 Bootloader, không có tín hiệu TX trên UART1; Flash trống dẫn tới `FATAL_FAULT`. | QG-2 |
| `TC-BOOT-08` | Bảo vệ khóa sau Handoff | Firmware trong Flash cố tình: (a) ghi/xóa eFlash, (b) thực thi vùng ngoài `image_bytes` hoặc trên SRAM, (c) ghi lại `BOOT_CTRL.FLASH_EXEC_EN`. | Mọi thao tác đều bị phần cứng chặn (bus error / PMP exception). | QG-2 / QG-3 |
| `TC-BOOT-09` | Tiêm lỗi Lockstep / ECC trong Boot | Tiêm lệch lockstep CPU hoặc lỗi ECC 2-bit trên bus/bộ nhớ khi đang chạy Boot ROM. | Alert Handler kích hoạt ngay → Zeroization + Halt/Reset, không nhảy được sang Flash. | QG-3 |
| `TC-BOOT-10` | Tiêm lỗi Glitch bỏ qua kiểm tra | Mô phỏng lật bit kết quả trả về hoặc ép nhảy nhánh `if (verify_ok)` trong Boot ROM. | Bị phát hiện bởi `hardened_bool_t` + kiểm tra kép hoặc thiếu `FLASH_EXEC_EN` → `FATAL_FAULT`. | QG-3 |
| `TC-BOOT-11` | Lifecycle bị hỏng/glitch | Ép `BOOT_CTRL.LIFECYCLE` sang giá trị khác `DEV`/`PROD` (ví dụ `0x0000_0000` hoặc lật 1 bit). | Boot ROM vào thẳng `FATAL_FAULT` ngay bước 2. | QG-3 |
| `TC-BOOT-12` | Đo thời gian & năng lượng Boot | Đo số chu kỳ và công suất (SAIF) cho Fast Boot & Cold Boot ở 30 MHz. | Fast Boot `≤ 5 ms`; công suất đỉnh nằm trong ngân sách `≤ 2,2 mW` (QG-4). | QG-3 / QG-4 |

---

## 9. Danh mục Điểm Cần Chốt Cùng HCMUS (Trước `12/02/2027`)

1. **Nguồn phần cứng cho `BOOT_CTRL.LIFECYCLE`**: Chốt nguồn lưu bit chuyển `DEV → PROD` (OTP/eFuse riêng hay trang OTP đặc biệt của macro eFlash) và cơ chế ghi lập trình bit này tại nhà máy.
2. **Thông số macro eFlash cuối cùng**: Xác nhận tổng dung lượng, kích thước trang (`PAGE_SIZE`), độ rộng từ ghi tối thiểu (để chốt căn lề `0xF880` cho Verified Record 56 byte) và Register Map `FLASH_CTRL` v1.0.
3. **Register Map các IP mật mã Gói 1**: Cần nhận sớm Register Map của **SHA-256**, **TRNG Dual-RO + PRNG**, và **CIOS Montgomery** (hạn `15/01/2027`) để team SW tách và viết sẵn 3 file adapter (`boot_hash.c`, `boot_rng.c`, `boot_mont.c`) cho Boot ROM.
4. **Quyết định lõi CPU (`Ibex DCLS` vs `CV32E40S`)**: Xác nhận sớm số lượng entry PMP khả dụng, hành vi `mseccfg` (nếu bật ePMP) và chuẩn ISA (`rv32imc_zicsr_zifencei`) trước khi đóng băng bản build `boot_rom.vmem`.
5. **Thẩm định Ban Cơ yếu**: Đề xuất gửi kèm bản đặc tả Boot Flow này trong đợt review kiến trúc sớm (tháng 1–2/2027) để chốt sự chấp thuận cho cơ chế **Fast Boot kiểm tra lại SHA-256 toàn ảnh** và **Root Public Key nhúng Mask ROM**.
