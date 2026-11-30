#include <stdbool.h>

#include "honhon.h"
#include "honhon_hal_uart.h"
#include "hw/top/hmac_regs.h"
#include "sw/device/lib/base/mmio.h"

enum {
  kDigestWords = 8,
  kHexCharsPerWord = 8,
  kPollLimit = 10000,
  kLineCapacity = 1024,
};

typedef enum {
  kLineReady,
  kLineTooLong,
  kLineUartError,
} LineResult;

typedef enum {
  kInputText,
  kInputEscape,
  kInputEscapeSequence,
} InputState;

static HAL_StatusTypeDef write_text(const UART_HandleTypeDef *uart,
                                    const char *text) {
  size_t length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static LineResult read_line(const UART_HandleTypeDef *uart, uint8_t *line,
                            size_t *length, bool *skip_lf) {
  *length = 0;
  bool too_long = false;
  InputState input = kInputText;
  uint8_t byte;
  while (HAL_UART_Receive(uart, &byte, 1) == HAL_OK) {
    if (byte == '\n' && *skip_lf) {
      *skip_lf = false;
      continue;
    }
    *skip_lf = byte == '\r';

    if (byte == '\r' || byte == '\n') {
      if (write_text(uart, "\r\n") != HAL_OK) {
        return kLineUartError;
      }
      return too_long ? kLineTooLong : kLineReady;
    }
    // Discard the remainder of an overlong line so its prefix is never hashed.
    if (too_long) {
      continue;
    }
    if (byte == 0x1b) {
      input = kInputEscape;
    } else if (input == kInputEscape) {
      input = byte == '[' || byte == 'O' ? kInputEscapeSequence : kInputText;
    } else if (input == kInputEscapeSequence) {
      if (byte >= 0x40 && byte <= 0x7e) {
        input = kInputText;
      }
    } else if (byte == '\b' || byte == 0x7f) {
      if (*length > 0) {
        // Remove the last UTF-8 code point, including its continuation bytes.
        do {
          --*length;
        } while (*length > 0 && (line[*length] & 0xc0u) == 0x80u);
        if (write_text(uart, "\b \b") != HAL_OK) {
          return kLineUartError;
        }
      }
    } else if (byte >= ' ' || byte == '\t') {
      if (*length == kLineCapacity) {
        too_long = true;
        if (write_text(uart, "\a") != HAL_OK) {
          return kLineUartError;
        }
      } else {
        line[*length] = byte;
        ++*length;
        if (HAL_UART_Transmit(uart, &byte, 1) != HAL_OK) {
          return kLineUartError;
        }
      }
    }
  }
  return kLineUartError;
}

static bool sha256(mmio_region_t hmac, const uint8_t *message, size_t length,
                    uint32_t digest[kDigestWords]) {
  const uint32_t done = 1u << HMAC_INTR_STATE_HMAC_DONE_BIT;
  const uint32_t error = 1u << HMAC_INTR_STATE_HMAC_ERR_BIT;
  uint32_t config = bitfield_field32_write(HMAC_CFG_REG_RESVAL, HMAC_CFG_DIGEST_SIZE_FIELD,
                                          HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_256);
  config |= 1u << HMAC_CFG_SHA_EN_BIT;

  // Disable SHA between messages to clear the digest from the previous hash.
  mmio_region_write32(hmac, HMAC_CFG_REG_OFFSET, HMAC_CFG_REG_RESVAL);
  mmio_region_write32(hmac, HMAC_INTR_STATE_REG_OFFSET, done | error);
  mmio_region_write32(hmac, HMAC_CFG_REG_OFFSET, config);
  mmio_region_write32(hmac, HMAC_CMD_REG_OFFSET, 1u << HMAC_CMD_HASH_START_BIT);
  for (size_t i = 0; i < length; ++i) {
    // The TL-UL FIFO interface stalls writes while its input packer is full.
    mmio_region_write8(hmac, HMAC_MSG_FIFO_REG_OFFSET, message[i]);
  }
  mmio_region_write32(hmac, HMAC_CMD_REG_OFFSET, 1u << HMAC_CMD_HASH_PROCESS_BIT);

  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t state = mmio_region_read32(hmac, HMAC_INTR_STATE_REG_OFFSET);
    if ((state & error) != 0) {
      return false;
    }
    if ((state & done) != 0) {
      for (size_t word = 0; word < kDigestWords; ++word) {
        digest[word] = mmio_region_read32(hmac, HMAC_DIGEST_0_REG_OFFSET + word * 4);
      }
      mmio_region_write32(hmac, HMAC_INTR_STATE_REG_OFFSET, done);
      return true;
    }
  }
  return false;
}

static HAL_StatusTypeDef print_digest(const UART_HandleTypeDef *uart,
                                      const uint32_t digest[kDigestWords]) {
  static const uint8_t hex[] = "0123456789abcdef";
  uint8_t output[kDigestWords * kHexCharsPerWord];
  for (size_t word = 0; word < kDigestWords; ++word) {
    for (size_t ch = 0; ch < kHexCharsPerWord; ++ch) {
      const unsigned shift = 4 * (kHexCharsPerWord - 1 - ch);
      output[word * kHexCharsPerWord + ch] = hex[(digest[word] >> shift) & 0xfu];
    }
  }
  if (write_text(uart, "SHA-256 = ") != HAL_OK ||
      HAL_UART_Transmit(uart, output, sizeof(output)) != HAL_OK) {
    return HAL_ERROR;
  }
  return write_text(uart, "\r\n");
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = HONHON_UART0_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = HONHON_UART_BAUD,
  };
  static const char prompt[] = "sha256> ";
  if (HAL_UART_Init(&uart) != HAL_OK ||
      write_text(&uart, "SHA-256 UART terminal\r\n"
                         "Enter text (max 1024 bytes) and press Enter.\r\n") != HAL_OK ||
      write_text(&uart, prompt) != HAL_OK) {
    return 1;
  }

  uint8_t line[kLineCapacity];
  bool skip_lf = false;
  const mmio_region_t hmac = mmio_region_from_addr(HONHON_HMAC_BASE);
  while (true) {
    size_t length;
    const LineResult result = read_line(&uart, line, &length, &skip_lf);
    if (result == kLineUartError) {
      return 1;
    }
    if (result == kLineTooLong) {
      if (write_text(&uart, "ERROR: line exceeds 1024 bytes. Try again.\r\n") != HAL_OK) {
        return 1;
      }
    } else {
      uint32_t digest[kDigestWords];
      if (!sha256(hmac, line, length, digest)) {
        write_text(&uart, "ERROR: SHA-256 error or timeout. Restart VP.\r\n");
        return 1;
      }
      if (print_digest(&uart, digest) != HAL_OK) {
        return 1;
      }
    }
    if (write_text(&uart, prompt) != HAL_OK) {
      return 1;
    }
  }
}
