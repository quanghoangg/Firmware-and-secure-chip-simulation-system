#include <stdbool.h>

#include "honhon.h"
#include "honhon_hal_csrng.h"
#include "honhon_hal_edn.h"
#include "honhon_hal_entropy_src.h"
#include "honhon_hal_kmac.h"
#include "honhon_hal_uart.h"

enum {
  kLineCapacity = 256,
  kTagBytes = 32,
};

// NIST KMAC128 example with empty customization and a 256-bit output.
static const uint8_t kTestMessage[] = {0x00, 0x01, 0x02, 0x03};
static const uint8_t kDemoKey[] = {
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f,
};
static const uint8_t kTestTag[] = {
    0xe5, 0x78, 0x0b, 0x0d, 0x3e, 0xa6, 0xf7, 0xd3, 0xa4, 0x29, 0xc5, 0x70, 0x6a, 0xa4, 0x3a, 0x00,
    0xfa, 0xdb, 0xd7, 0xd4, 0x96, 0x28, 0x83, 0x9e, 0x31, 0x87, 0x24, 0x3f, 0x45, 0x6e, 0xe1, 0x4e,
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
    // Discard the remainder of an overlong line so its prefix does not reach the MAC engine.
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

static HAL_StatusTypeDef compute_tag(const KMAC_HandleTypeDef *kmac,
                                     const uint8_t *message, size_t length,
                                     uint8_t tag[kTagBytes]) {
  return HAL_KMAC_Compute(kmac, HAL_KMAC_128, kDemoKey, NULL, sizeof(kDemoKey),
                          NULL, 0, message, length, tag, kTagBytes);
}

static bool self_test(const KMAC_HandleTypeDef *kmac) {
  uint8_t tag[kTagBytes];
  if (compute_tag(kmac, kTestMessage, sizeof(kTestMessage), tag) != HAL_OK) {
    return false;
  }
  for (size_t i = 0; i < sizeof(tag); ++i) {
    if (tag[i] != kTestTag[i]) {
      return false;
    }
  }
  return true;
}

static HAL_StatusTypeDef print_tag(const UART_HandleTypeDef *uart,
                                   const uint8_t tag[kTagBytes]) {
  static const uint8_t hex[] = "0123456789abcdef";
  uint8_t output[2 * kTagBytes];
  for (size_t i = 0; i < kTagBytes; ++i) {
    output[2 * i] = hex[tag[i] >> 4];
    output[2 * i + 1] = hex[tag[i] & 0xfu];
  }
  if (write_text(uart, "KMAC128 = ") != HAL_OK ||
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
  const ENTROPY_SRC_HandleTypeDef entropy = {.Instance = HONHON_ENTROPY_SRC_BASE};
  const CSRNG_HandleTypeDef csrng = {.Instance = HONHON_CSRNG_BASE};
  const EDN_HandleTypeDef edn = {
      .Instance = HONHON_EDN_BASE,
      .GenerateBlocks = 1,
      .RequestsBetweenReseeds = 4,
  };
  const KMAC_HandleTypeDef kmac = {.Instance = HONHON_KMAC_BASE};
  if (HAL_UART_Init(&uart) != HAL_OK ||
      write_text(&uart, "KMAC128 UART terminal\r\n") != HAL_OK) {
    return 1;
  }
  if (HAL_ENTROPY_SRC_Init(&entropy) != HAL_OK || HAL_CSRNG_Init(&csrng) != HAL_OK ||
      HAL_EDN_Init(&edn) != HAL_OK || HAL_KMAC_Init(&kmac) != HAL_OK) {
    write_text(&uart, "ERROR: KMAC or entropy initialization failed.\r\n");
    return 1;
  }
  if (!self_test(&kmac)) {
    write_text(&uart, "NIST KMAC128 self-test FAIL\r\n");
    return 1;
  }
  if (write_text(&uart, "NIST KMAC128 self-test PASS\r\n"
                         "Enter text (max 256 bytes) and press Enter.\r\n") != HAL_OK) {
    return 1;
  }

  uint8_t line[kLineCapacity];
  bool skip_lf = false;
  for (;;) {
    if (write_text(&uart, "kmac> ") != HAL_OK) {
      return 1;
    }
    size_t length;
    const LineResult result = read_line(&uart, line, &length, &skip_lf);
    if (result == kLineUartError) {
      return 1;
    }
    if (result == kLineTooLong) {
      if (write_text(&uart, "ERROR: line exceeds 256 bytes. Try again.\r\n") != HAL_OK) {
        return 1;
      }
      continue;
    }

    uint8_t tag[kTagBytes];
    if (compute_tag(&kmac, line, length, tag) != HAL_OK) {
      write_text(&uart, "ERROR: KMAC error or timeout. Restart VP.\r\n");
      return 1;
    }
    if (print_tag(&uart, tag) != HAL_OK) {
      return 1;
    }
  }
}
