#include "uart_boot.h"

#include <stddef.h>
#include <stdint.h>

#include "boot_flash.h"
#include "boot_uart.h"
#include "cccd.h"

enum {
  kHeaderBytes = 12u,
  kMaxChunkBytes = 256u,

  kReqMagicWord = 0x43434344u,  // "CCCD" shifted in byte-by-byte MSB->LSB.

  kCmdSync = 0x01u,
  kCmdErasePage = 0x02u,
  kCmdWriteChunk = 0x03u,
  kCmdBoot = 0x04u,

  kStatusOk = 0x00u,
  kStatusErrCrc = 0x01u,
  kStatusErrParam = 0x02u,
  kStatusErrFlash = 0x03u,
  kStatusErrCmd = 0x04u,
};

_Static_assert(CCCD_FLASH_PAGE_SIZE <= 0xFFFFu &&
                   (CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE) <= 0xFFFFu,
               "Flash geometry must fit in SYNC info field");

static uint32_t load_le32(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
         ((uint32_t)bytes[3] << 24);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8u; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1u) != 0u ? 0xEDB88320u : 0u);
    }
  }
  return crc;
}

static void send_response(uint8_t status, uint8_t cmd, uint32_t info) {
  uint8_t resp[12];
  resp[0] = 'R';
  resp[1] = 'S';
  resp[2] = 'P';
  resp[3] = '!';
  resp[4] = status;
  resp[5] = cmd;
  resp[6] = 0u;
  resp[7] = 0u;
  resp[8] = (uint8_t)(info & 0xFFu);
  resp[9] = (uint8_t)((info >> 8) & 0xFFu);
  resp[10] = (uint8_t)((info >> 16) & 0xFFu);
  resp[11] = (uint8_t)((info >> 24) & 0xFFu);
  boot_uart0_tx(resp, sizeof(resp));
}

static void wait_for_magic(void) {
  uint32_t window = 0u;
  while (window != kReqMagicWord) {
    window = (window << 8) | boot_uart0_rx_byte();
  }
}

bool uart_boot_load(void) {
  if (!boot_flash_set_access(kBootFlashAccessReadWrite)) {
    return false;
  }

  boot_uart0_init();
  boot_uart1_log("CCCD_BOOT_READY\r\n");

  uint8_t header[kHeaderBytes];
  uint8_t data[kMaxChunkBytes];
  uint8_t crc_buf[4];

  for (;;) {
    wait_for_magic();
    boot_uart0_rx(header, sizeof(header));

    const uint8_t cmd = header[0];
    const uint32_t addr = load_le32(&header[4]);
    const uint32_t len = load_le32(&header[8]);

    if (len > kMaxChunkBytes) {
      send_response(kStatusErrParam, cmd, 0u);
      continue;
    }

    if (len > 0u) {
      boot_uart0_rx(data, len);
    }
    boot_uart0_rx(crc_buf, sizeof(crc_buf));

    uint32_t computed_crc = 0xFFFFFFFFu;
    computed_crc = crc32_update(computed_crc, header, sizeof(header));
    computed_crc = crc32_update(computed_crc, data, len);
    computed_crc ^= 0xFFFFFFFFu;

    if (computed_crc != load_le32(crc_buf)) {
      send_response(kStatusErrCrc, cmd, 0u);
      continue;
    }

    if ((header[1] | header[2] | header[3]) != 0u) {
      send_response(kStatusErrParam, cmd, 0u);
      continue;
    }

    switch (cmd) {
      case kCmdSync: {
        if (addr != 0u || len != 0u) {
          send_response(kStatusErrParam, cmd, 0u);
          break;
        }
        const uint32_t info =
            ((uint32_t)CCCD_FLASH_PAGE_SIZE << 16) | (CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE);
        send_response(kStatusOk, cmd, info);
        break;
      }

      case kCmdErasePage: {
        if (len != 0u || addr >= CCCD_FLASH_SIZE || (addr % CCCD_FLASH_PAGE_SIZE) != 0u) {
          send_response(kStatusErrParam, cmd, 0u);
          break;
        }
        if (!boot_flash_erase_page(addr)) {
          send_response(kStatusErrFlash, cmd, 0u);
          break;
        }
        send_response(kStatusOk, cmd, 0u);
        break;
      }

      case kCmdWriteChunk: {
        if ((addr % 4u) != 0u || len < 4u || (len % 4u) != 0u || addr > CCCD_FLASH_SIZE ||
            len > CCCD_FLASH_SIZE - addr) {
          send_response(kStatusErrParam, cmd, 0u);
          break;
        }
        if (!boot_flash_program(addr, data, len)) {
          send_response(kStatusErrFlash, cmd, 0u);
          break;
        }
        send_response(kStatusOk, cmd, 0u);
        break;
      }

      case kCmdBoot: {
        if (addr != 0u || len != 0u) {
          send_response(kStatusErrParam, cmd, 0u);
          break;
        }
        if (!boot_flash_set_access(kBootFlashAccessReadOnly)) {
          send_response(kStatusErrFlash, cmd, 0u);
          break;
        }
        send_response(kStatusOk, cmd, 0u);
        boot_uart0_deinit();
        boot_uart1_log("[BOOT] Flash programmed. Press 'reset' to boot.\r\n");
        return true;
      }

      default:
        send_response(kStatusErrCmd, cmd, 0u);
        break;
    }
  }
}
