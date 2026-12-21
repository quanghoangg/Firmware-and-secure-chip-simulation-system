#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd.h"
#include "cccd_hal_aes.h"
#include "cccd_hal_csrng.h"
#include "cccd_hal_edn.h"
#include "cccd_hal_entropy_src.h"
#include "cccd_hal_uart.h"
#include "vectors.h"

enum {
  kMaxMessageBytes = 256,
  kHexPrefixBytes = 4,
  kLineCapacity = kHexPrefixBytes + 2 * kMaxMessageBytes,
};

typedef enum {
  kLineReady,
  kLineTooLong,
  kUartError,
} LineResult;

static bool write_text(const UART_HandleTypeDef *uart, const char *text) {
  size_t length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length) == HAL_OK;
}

static bool erase_utf8_char(const UART_HandleTypeDef *uart, const uint8_t *line,
                            size_t *length) {
  if (*length == 0) {
    return true;
  }
  do {
    --*length;
  } while (*length > 0 && (line[*length] & 0xc0u) == 0x80u);
  return write_text(uart, "\b \b");
}

static LineResult read_line(const UART_HandleTypeDef *uart, uint8_t *line,
                            size_t *length, bool *skip_lf) {
  *length = 0;
  bool too_long = false;
  uint8_t byte;
  while (HAL_UART_Receive(uart, &byte, 1) == HAL_OK) {
    if (byte == '\n' && *skip_lf) {
      *skip_lf = false;
      continue;
    }
    *skip_lf = byte == '\r';
    if (byte == '\r' || byte == '\n') {
      if (!write_text(uart, "\r\n")) {
        return kUartError;
      }
      return too_long ? kLineTooLong : kLineReady;
    }
    // Drain the rest of an overlong line so its prefix never reaches AES.
    if (too_long) {
      continue;
    }
    if (byte == '\b' || byte == 0x7f) {
      if (!erase_utf8_char(uart, line, length)) {
        return kUartError;
      }
      continue;
    }
    if (byte < ' ' && byte != '\t') {
      continue;
    }
    if (*length == kLineCapacity) {
      too_long = true;
      continue;
    }
    line[(*length)++] = byte;
    if (HAL_UART_Transmit(uart, &byte, 1) != HAL_OK) {
      return kUartError;
    }
  }
  return kUartError;
}

static int hex_value(uint8_t byte) {
  if (byte >= '0' && byte <= '9') {
    return byte - '0';
  }
  if (byte >= 'a' && byte <= 'f') {
    return byte - 'a' + 10;
  }
  if (byte >= 'A' && byte <= 'F') {
    return byte - 'A' + 10;
  }
  return -1;
}

static bool decode_message(uint8_t *line, size_t *length) {
  if (*length < kHexPrefixBytes ||
      line[0] != 'h' || line[1] != 'e' || line[2] != 'x' || line[3] != ':') {
    return *length <= kMaxMessageBytes;
  }

  const size_t digits = *length - kHexPrefixBytes;
  if (digits == 0 || digits % 2 != 0) {
    return false;
  }
  // Decoded bytes fit at the front of the input buffer.
  for (size_t i = 0; i < digits / 2; ++i) {
    const int high = hex_value(line[kHexPrefixBytes + 2 * i]);
    const int low = hex_value(line[kHexPrefixBytes + 2 * i + 1]);
    if (high < 0 || low < 0) {
      return false;
    }
    line[i] = (uint8_t)((high << 4) | low);
  }
  *length = digits / 2;
  return true;
}

static bool print_blocks_hex(const UART_HandleTypeDef *uart, const char *label,
                             const uint8_t *bytes, size_t block_count) {
  static const char hex[] = "0123456789abcdef";
  if (!write_text(uart, label)) {
    return false;
  }
  for (size_t block = 0; block < block_count; ++block) {
    uint8_t digits[2 * HAL_AES_BLOCK_BYTES];
    for (size_t i = 0; i < HAL_AES_BLOCK_BYTES; ++i) {
      const uint8_t byte = bytes[block * HAL_AES_BLOCK_BYTES + i];
      digits[2 * i] = hex[byte >> 4];
      digits[2 * i + 1] = hex[byte & 0xf];
    }
    if (HAL_UART_Transmit(uart, digits, sizeof(digits)) != HAL_OK) {
      return false;
    }
  }
  return write_text(uart, "\r\n");
}

static bool write_number(const UART_HandleTypeDef *uart, uint32_t number) {
  uint8_t digits[10];
  size_t start = sizeof(digits);
  do {
    digits[--start] = '0' + number % 10;
    number /= 10;
  } while (number != 0);
  return HAL_UART_Transmit(uart, digits + start, sizeof(digits) - start) == HAL_OK;
}

static bool encrypt_message(const UART_HandleTypeDef *uart, const AES_HandleTypeDef *aes,
                            uint8_t *message, size_t length) {
  // An empty text line is still a valid all-zero demo block.
  const size_t block_count =
      length == 0 ? 1 : (length + HAL_AES_BLOCK_BYTES - 1) / HAL_AES_BLOCK_BYTES;
  for (size_t i = length; i < block_count * HAL_AES_BLOCK_BYTES; ++i) {
    message[i] = 0;
  }

  for (size_t i = 0; i < block_count; ++i) {
    uint8_t *block = message + i * HAL_AES_BLOCK_BYTES;
    // The UART HAL finishes transmitting the header before the VP prints the trace.
    if (!write_text(uart, "Block ") || !write_number(uart, i + 1) ||
        !write_text(uart, "/") || !write_number(uart, block_count) ||
        !write_text(uart, "\r\n") || !print_blocks_hex(uart, "Plaintext  ", block, 1)) {
      return false;
    }
    if (HAL_AES_ProcessBlock(aes, block, block) != HAL_OK) {
      write_text(uart, "ERROR: AES alert or timeout.\r\n");
      return false;
    }
  }
  return print_blocks_hex(uart, "Ciphertext ", message, block_count);
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = CCCD_UART1_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  if (HAL_UART_Init(&uart) != HAL_OK ||
      !write_text(&uart, "AES-128 ECB round trace\r\n"
                         "Enter up to 256 bytes as text or hex:<pairs of digits>.\r\n") ||
      !print_blocks_hex(&uart, "Demo key   ", kDemoKey, 1)) {
    return 1;
  }

  const ENTROPY_SRC_HandleTypeDef entropy = {.Instance = CCCD_ENTROPY_SRC_BASE};
  const CSRNG_HandleTypeDef csrng = {.Instance = CCCD_CSRNG_BASE};
  const EDN_HandleTypeDef edn = {
      .Instance = CCCD_EDN_BASE,
      .GenerateBlocks = 1,
      .RequestsBetweenReseeds = 4,
  };
  const AES_HandleTypeDef aes = {
      .Instance = CCCD_AES_BASE,
      .Mode = HAL_AES_ECB,
      .Operation = HAL_AES_ENCRYPT,
  };
  // The public demo vector uses an all-zero second key share.
  if (HAL_ENTROPY_SRC_Init(&entropy) != HAL_OK || HAL_CSRNG_Init(&csrng) != HAL_OK ||
      HAL_EDN_Init(&edn) != HAL_OK ||
      HAL_AES_Init(&aes, kDemoKey, NULL, sizeof(kDemoKey), NULL) != HAL_OK) {
    write_text(&uart, "ERROR: entropy or AES initialization failed.\r\n");
    return 1;
  }

  uint8_t line[kLineCapacity];
  bool skip_lf = false;
  for (;;) {
    if (!write_text(&uart, "aes> ")) {
      return 1;
    }
    size_t length;
    const LineResult result = read_line(&uart, line, &length, &skip_lf);
    if (result == kUartError) {
      return 1;
    }
    if (result == kLineTooLong || !decode_message(line, &length)) {
      if (!write_text(&uart, "ERROR: enter up to 256 bytes as text or hex:<pairs of digits>.\r\n")) {
        return 1;
      }
      continue;
    }
    if (!encrypt_message(&uart, &aes, line, length)) {
      return 1;
    }
  }
}
