#include <stdbool.h>

#include "cccd.h"
#include "cccd_hal_csrng.h"
#include "cccd_hal_edn.h"
#include "cccd_hal_entropy_src.h"
#include "cccd_hal_kmac.h"
#include "cccd_hal_uart.h"
#include "vectors.h"

enum {
  kLineCapacity = 256,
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

static bool consume_escape(uint8_t byte, InputState *input) {
  if (byte == 0x1b) {
    *input = kInputEscape;
    return true;
  }
  if (*input == kInputEscape) {
    *input = (byte == '[' || byte == 'O') ? kInputEscapeSequence : kInputText;
    return true;
  }
  if (*input == kInputEscapeSequence) {
    if (byte >= 0x40 && byte <= 0x7e) {
      *input = kInputText;
    }
    return true;
  }
  return false;
}

static HAL_StatusTypeDef erase_utf8_char(const UART_HandleTypeDef *uart,
                                         const uint8_t *line, size_t *length) {
  if (*length == 0) {
    return HAL_OK;
  }
  // Remove the last UTF-8 code point, including its continuation bytes.
  do {
    --*length;
  } while (*length > 0 && (line[*length] & 0xc0u) == 0x80u);
  return write_text(uart, "\b \b");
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
    if (too_long || consume_escape(byte, &input)) {
      continue;
    }
    if (byte == '\b' || byte == 0x7f) {
      if (erase_utf8_char(uart, line, length) != HAL_OK) {
        return kLineUartError;
      }
      continue;
    }
    if (byte < ' ' && byte != '\t') {
      continue;
    }
    if (*length == kLineCapacity) {
      too_long = true;
      if (write_text(uart, "\a") != HAL_OK) {
        return kLineUartError;
      }
      continue;
    }
    line[(*length)++] = byte;
    if (HAL_UART_Transmit(uart, &byte, 1) != HAL_OK) {
      return kLineUartError;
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
      .Instance = CCCD_UART1_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  const ENTROPY_SRC_HandleTypeDef entropy = {.Instance = CCCD_ENTROPY_SRC_BASE};
  const CSRNG_HandleTypeDef csrng = {.Instance = CCCD_CSRNG_BASE};
  const EDN_HandleTypeDef edn = {
      .Instance = CCCD_EDN_BASE,
      .GenerateBlocks = 1,
      .RequestsBetweenReseeds = 4,
  };
  const KMAC_HandleTypeDef kmac = {.Instance = CCCD_KMAC_BASE};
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
