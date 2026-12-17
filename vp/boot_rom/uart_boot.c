#include "uart_boot.h"

#include <stddef.h>
#include <stdint.h>

#include "cccd.h"

enum {
  kFlashPollLimit = 200000u,
  kUartPollLimit = 200000u,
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
_Static_assert(CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE <= FLASH_CTRL_MP_REGION_SIZE_MASK,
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

static bool uart_wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value) {
  for (unsigned i = 0; i < kUartPollLimit; ++i) {
    if ((*reg & mask) == value) {
      return true;
    }
  }
  return false;
}

void boot_uart1_log(const char *msg) {
  const uint32_t nco =
      (uint32_t)((((uint64_t)CCCD_UART_BAUD << 20) / CCCD_CLOCK_HZ) & UART_CTRL_NCO_MASK);
  UART1->CTRL = CCCD_FIELD_PREP(UART_CTRL_NCO_MASK, UART_CTRL_NCO_POS, nco) | UART_CTRL_TX;
  while (*msg != '\0') {
    if (!uart_wait_bits(&UART1->STATUS, UART_STATUS_TXFULL, 0u)) {
      return;
    }
    UART1->WDATA = (uint8_t)*msg++;
  }
  (void)uart_wait_bits(&UART1->STATUS, UART_STATUS_TXIDLE, UART_STATUS_TXIDLE);
}

static void uart_init(void) {
  UART0->CTRL = 0u;
  UART0->FIFO_CTRL = UART_FIFO_CTRL_RXRST | UART_FIFO_CTRL_TXRST;
  UART0->OVRD = 0u;
  UART0->TIMEOUT_CTRL = 0u;
  UART0->INTR_ENABLE = 0u;
  UART0->INTR_STATE = 0xFFFFFFFFu;

  const uint32_t nco =
      (uint32_t)((((uint64_t)CCCD_UART_BAUD << 20) / CCCD_CLOCK_HZ) & UART_CTRL_NCO_MASK);
  UART0->CTRL = CCCD_FIELD_PREP(UART_CTRL_NCO_MASK, UART_CTRL_NCO_POS, nco) |
                UART_CTRL_TX | UART_CTRL_RX;
}

static void uart_tx_byte(uint8_t byte) {
  while ((UART0->STATUS & UART_STATUS_TXFULL) != 0u) {
  }
  UART0->WDATA = byte;
}

static void uart_tx_bytes(const uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    uart_tx_byte(data[i]);
  }
}

static uint8_t uart_rx_byte(void) {
  while ((UART0->STATUS & UART_STATUS_RXEMPTY) != 0u) {
  }
  return (uint8_t)(UART0->RDATA & UART_RDATA_MASK);
}

static void uart_rx_bytes(uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    data[i] = uart_rx_byte();
  }
}

static void uart_wait_tx_idle(void) {
  while ((UART0->STATUS & UART_STATUS_TXIDLE) == 0u) {
  }
}

static void uart_deinit(void) {
  uart_wait_tx_idle();
  UART0->CTRL = 0u;
  UART0->FIFO_CTRL = UART_FIFO_CTRL_RXRST | UART_FIFO_CTRL_TXRST;
  UART0->INTR_STATE = 0xFFFFFFFFu;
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

static bool flash_wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value) {
  for (unsigned i = 0; i < kFlashPollLimit; ++i) {
    if ((*reg & mask) == value) {
      return true;
    }
  }
  return false;
}

static bool flash_wait_idle(void) {
  return flash_wait_bits(&FLASH_CTRL->CTRL_REGWEN, FLASH_CTRL_CTRL_REGWEN_EN,
                         FLASH_CTRL_CTRL_REGWEN_EN);
}

static bool flash_configure_region0(bool writable) {
  if (!flash_wait_idle()) {
    return false;
  }
  if ((FLASH_CTRL->REGION_CFG_REGWEN[0] & FLASH_CTRL_REGION_CFG_REGWEN_EN) == 0u) {
    return false;
  }

  const uint32_t bounds = CCCD_FIELD_PREP(FLASH_CTRL_MP_REGION_SIZE_MASK,
                                          FLASH_CTRL_MP_REGION_SIZE_POS,
                                          CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE);
  const uint32_t write_en = writable ? CCCD_MUBI4_TRUE : CCCD_MUBI4_FALSE;

  uint32_t config = FLASH_CTRL_MP_REGION_CFG_RESVAL;
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_RD_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_RD_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_PROG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_PROG_EN_POS, write_en);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_ERASE_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_ERASE_EN_POS, write_en);

  FLASH_CTRL->MP_REGION[0] = bounds;
  FLASH_CTRL->MP_REGION_CFG[0] = config;
  return true;
}

static bool flash_start_op(uint32_t offset, uint32_t op, uint32_t word_count) {
  if (!flash_wait_idle()) {
    return false;
  }
  FLASH_CTRL->OP_STATUS = 0u;
  FLASH_CTRL->ADDR = offset;

  uint32_t control = CCCD_FIELD_SET(FLASH_CTRL_CONTROL_RESVAL,
                                    FLASH_CTRL_CONTROL_OP_MASK,
                                    FLASH_CTRL_CONTROL_OP_POS, op);
  control = CCCD_FIELD_SET(control, FLASH_CTRL_CONTROL_NUM_MASK,
                           FLASH_CTRL_CONTROL_NUM_POS, word_count - 1u);
  control |= FLASH_CTRL_CONTROL_START;
  FLASH_CTRL->CONTROL = control;
  return true;
}

static bool flash_finish_op(void) {
  if (!flash_wait_bits(&FLASH_CTRL->OP_STATUS, FLASH_CTRL_OP_STATUS_DONE,
                       FLASH_CTRL_OP_STATUS_DONE)) {
    return false;
  }
  const uint32_t result = FLASH_CTRL->OP_STATUS;
  FLASH_CTRL->OP_STATUS = 0u;
  return (result & FLASH_CTRL_OP_STATUS_ERR) == 0u;
}

static bool flash_erase_page(uint32_t offset) {
  return flash_start_op(offset, FLASH_CTRL_CONTROL_OP_ERASE, 1u) && flash_finish_op();
}

static bool flash_program(uint32_t offset, const uint8_t *data, uint32_t byte_len) {
  const uint32_t window = FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES;
  uint32_t words_remaining = byte_len / sizeof(uint32_t);
  const uint8_t *cursor = data;

  while (words_remaining != 0u) {
    const uint32_t available = (window - (offset % window)) / sizeof(uint32_t);
    const uint32_t chunk = words_remaining < available ? words_remaining : available;
    if (!flash_start_op(offset, FLASH_CTRL_CONTROL_OP_PROG, chunk)) {
      return false;
    }
    for (uint32_t i = 0; i < chunk; ++i) {
      if (!flash_wait_bits(&FLASH_CTRL->STATUS, FLASH_CTRL_STATUS_PROG_FULL, 0u)) {
        return false;
      }
      FLASH_CTRL->PROG_FIFO = load_le32(cursor);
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
  boot_uart1_log("CCCD_BOOT_READY\r\n");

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
        boot_uart1_log("[BOOT] Flash programmed. Press 'reset' to boot.\r\n");
        return true;
      }

      default:
        send_response(kStatusErrCmd, cmd, 0u);
        break;
    }
  }
}
