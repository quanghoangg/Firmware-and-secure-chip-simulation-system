#include "uart_boot.h"

#include <stddef.h>
#include <stdint.h>

#include "cccd.h"
#include "hw/top/flash_ctrl_regs.h"
#include "hw/top/uart_regs.h"
#include "sw/device/lib/base/multibits.h"

#define REG32(base, offset) (*(volatile uint32_t *)((base) + (offset)))
#define BIT32(bit) (UINT32_C(1) << (bit))
#define FIELD(value, shift, mask, data) \
  (((value) & ~((uint32_t)(mask) << (shift))) | ((uint32_t)(data) << (shift)))

enum {
  kFlashPollLimit = 200000u,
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

_Static_assert(CCCD_FLASH_PAGE_SIZE == FLASH_CTRL_PARAM_BYTES_PER_PAGE,
               "Flash page geometry must match flash_ctrl");
_Static_assert(CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE <= FLASH_CTRL_MP_REGION_0_SIZE_0_MASK,
               "Flash region zero must cover the entire flash");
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

static void uart_init(void) {
  REG32(CCCD_UART0_BASE, UART_CTRL_REG_OFFSET) = 0u;
  REG32(CCCD_UART0_BASE, UART_FIFO_CTRL_REG_OFFSET) =
      BIT32(UART_FIFO_CTRL_RXRST_BIT) | BIT32(UART_FIFO_CTRL_TXRST_BIT);
  REG32(CCCD_UART0_BASE, UART_OVRD_REG_OFFSET) = 0u;
  REG32(CCCD_UART0_BASE, UART_TIMEOUT_CTRL_REG_OFFSET) = 0u;
  REG32(CCCD_UART0_BASE, UART_INTR_ENABLE_REG_OFFSET) = 0u;
  REG32(CCCD_UART0_BASE, UART_INTR_STATE_REG_OFFSET) = 0xFFFFFFFFu;

  const uint32_t nco =
      (uint32_t)((((uint64_t)CCCD_UART_BAUD << 20) / CCCD_CLOCK_HZ) & UART_CTRL_NCO_MASK);
  REG32(CCCD_UART0_BASE, UART_CTRL_REG_OFFSET) =
      (nco << UART_CTRL_NCO_OFFSET) | BIT32(UART_CTRL_TX_BIT) | BIT32(UART_CTRL_RX_BIT);
}

static void uart_tx_byte(uint8_t byte) {
  while ((REG32(CCCD_UART0_BASE, UART_STATUS_REG_OFFSET) & BIT32(UART_STATUS_TXFULL_BIT)) != 0u) {
  }
  REG32(CCCD_UART0_BASE, UART_WDATA_REG_OFFSET) = byte;
}

static void uart_tx_bytes(const uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    uart_tx_byte(data[i]);
  }
}

static void uart_tx_str(const char *str) {
  while (*str != '\0') {
    uart_tx_byte((uint8_t)*str++);
  }
}

static uint8_t uart_rx_byte(void) {
  while ((REG32(CCCD_UART0_BASE, UART_STATUS_REG_OFFSET) & BIT32(UART_STATUS_RXEMPTY_BIT)) != 0u) {
  }
  return (uint8_t)(REG32(CCCD_UART0_BASE, UART_RDATA_REG_OFFSET) & UART_RDATA_RDATA_MASK);
}

static void uart_rx_bytes(uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    data[i] = uart_rx_byte();
  }
}

static void uart_wait_tx_idle(void) {
  while ((REG32(CCCD_UART0_BASE, UART_STATUS_REG_OFFSET) & BIT32(UART_STATUS_TXIDLE_BIT)) == 0u) {
  }
}

static void uart_deinit(void) {
  uart_wait_tx_idle();
  REG32(CCCD_UART0_BASE, UART_CTRL_REG_OFFSET) = 0u;
  REG32(CCCD_UART0_BASE, UART_FIFO_CTRL_REG_OFFSET) =
      BIT32(UART_FIFO_CTRL_RXRST_BIT) | BIT32(UART_FIFO_CTRL_TXRST_BIT);
  REG32(CCCD_UART0_BASE, UART_INTR_STATE_REG_OFFSET) = 0xFFFFFFFFu;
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
  uart_tx_bytes(resp, sizeof(resp));
}

static void wait_for_magic(void) {
  uint32_t window = 0u;
  while (window != kReqMagicWord) {
    window = (window << 8) | uart_rx_byte();
  }
}

static bool flash_wait_bits(uint32_t offset, uint32_t mask, uint32_t value) {
  for (unsigned i = 0; i < kFlashPollLimit; ++i) {
    if ((REG32(CCCD_FLASH_CTRL_BASE, offset) & mask) == value) {
      return true;
    }
  }
  return false;
}

static bool flash_wait_idle(void) {
  const uint32_t ready = BIT32(FLASH_CTRL_CTRL_REGWEN_EN_BIT);
  return flash_wait_bits(FLASH_CTRL_CTRL_REGWEN_REG_OFFSET, ready, ready);
}

static bool flash_configure_region0(bool writable) {
  if (!flash_wait_idle()) {
    return false;
  }
  const uint32_t regwen = REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_REGION_CFG_REGWEN_0_REG_OFFSET);
  if ((regwen & BIT32(FLASH_CTRL_REGION_CFG_REGWEN_0_REGION_0_BIT)) == 0u) {
    return false;
  }

  const uint32_t bounds =
      (CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE) << FLASH_CTRL_MP_REGION_0_SIZE_0_OFFSET;
  const uint32_t write_en = writable ? (uint32_t)kMultiBitBool4True : (uint32_t)kMultiBitBool4False;

  uint32_t config = FLASH_CTRL_MP_REGION_CFG_0_REG_RESVAL;
  config = FIELD(config, FLASH_CTRL_MP_REGION_CFG_0_EN_0_OFFSET,
                 FLASH_CTRL_MP_REGION_CFG_0_EN_0_MASK, kMultiBitBool4True);
  config = FIELD(config, FLASH_CTRL_MP_REGION_CFG_0_RD_EN_0_OFFSET,
                 FLASH_CTRL_MP_REGION_CFG_0_RD_EN_0_MASK, kMultiBitBool4True);
  config = FIELD(config, FLASH_CTRL_MP_REGION_CFG_0_PROG_EN_0_OFFSET,
                 FLASH_CTRL_MP_REGION_CFG_0_PROG_EN_0_MASK, write_en);
  config = FIELD(config, FLASH_CTRL_MP_REGION_CFG_0_ERASE_EN_0_OFFSET,
                 FLASH_CTRL_MP_REGION_CFG_0_ERASE_EN_0_MASK, write_en);

  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_REGION_0_REG_OFFSET) = bounds;
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_REGION_CFG_0_REG_OFFSET) = config;
  return true;
}

static bool flash_start_op(uint32_t offset, uint32_t op, uint32_t word_count) {
  if (!flash_wait_idle()) {
    return false;
  }
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_OP_STATUS_REG_OFFSET) = 0u;
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_ADDR_REG_OFFSET) = offset;

  uint32_t control = FIELD(FLASH_CTRL_CONTROL_REG_RESVAL, FLASH_CTRL_CONTROL_OP_OFFSET,
                           FLASH_CTRL_CONTROL_OP_MASK, op);
  control = FIELD(control, FLASH_CTRL_CONTROL_NUM_OFFSET, FLASH_CTRL_CONTROL_NUM_MASK,
                  word_count - 1u);
  control |= BIT32(FLASH_CTRL_CONTROL_START_BIT);
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_CONTROL_REG_OFFSET) = control;
  return true;
}

static bool flash_finish_op(void) {
  const uint32_t done = BIT32(FLASH_CTRL_OP_STATUS_DONE_BIT);
  if (!flash_wait_bits(FLASH_CTRL_OP_STATUS_REG_OFFSET, done, done)) {
    return false;
  }
  const uint32_t result = REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_OP_STATUS_REG_OFFSET);
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_OP_STATUS_REG_OFFSET) = 0u;
  return (result & BIT32(FLASH_CTRL_OP_STATUS_ERR_BIT)) == 0u;
}

static bool flash_erase_page(uint32_t offset) {
  return flash_start_op(offset, FLASH_CTRL_CONTROL_OP_VALUE_ERASE, 1u) && flash_finish_op();
}

static bool flash_program(uint32_t offset, const uint8_t *data, uint32_t byte_len) {
  const uint32_t fifo_full = BIT32(FLASH_CTRL_STATUS_PROG_FULL_BIT);
  const uint32_t window = FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES;
  uint32_t words_remaining = byte_len / sizeof(uint32_t);
  const uint8_t *cursor = data;

  while (words_remaining != 0u) {
    const uint32_t available = (window - (offset % window)) / sizeof(uint32_t);
    const uint32_t chunk = words_remaining < available ? words_remaining : available;
    if (!flash_start_op(offset, FLASH_CTRL_CONTROL_OP_VALUE_PROG, chunk)) {
      return false;
    }
    for (uint32_t i = 0; i < chunk; ++i) {
      if (!flash_wait_bits(FLASH_CTRL_STATUS_REG_OFFSET, fifo_full, 0u)) {
        return false;
      }
      REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_PROG_FIFO_REG_OFFSET) = load_le32(cursor);
      cursor += sizeof(uint32_t);
    }
    if (!flash_finish_op()) {
      return false;
    }
    offset += chunk * sizeof(uint32_t);
    words_remaining -= chunk;
  }
  return true;
}

bool uart_boot_load(void) {
  if (!flash_configure_region0(true)) {
    return false;
  }

  uart_init();
  uart_tx_str("CCCD_BOOT_READY\r\n");

  uint8_t header[kHeaderBytes];
  uint8_t data[kMaxChunkBytes];
  uint8_t crc_buf[4];

  for (;;) {
    wait_for_magic();
    uart_rx_bytes(header, sizeof(header));

    const uint8_t cmd = header[0];
    const uint32_t addr = load_le32(&header[4]);
    const uint32_t len = load_le32(&header[8]);

    if (len > kMaxChunkBytes) {
      send_response(kStatusErrParam, cmd, 0u);
      continue;
    }

    if (len > 0u) {
      uart_rx_bytes(data, len);
    }
    uart_rx_bytes(crc_buf, sizeof(crc_buf));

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
        if (!flash_erase_page(addr)) {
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
        if (!flash_program(addr, data, len)) {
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
        if (!flash_configure_region0(false)) {
          send_response(kStatusErrFlash, cmd, 0u);
          break;
        }
        send_response(kStatusOk, cmd, 0u);
        uart_deinit();
        return true;
      }

      default:
        send_response(kStatusErrCmd, cmd, 0u);
        break;
    }
  }
}
