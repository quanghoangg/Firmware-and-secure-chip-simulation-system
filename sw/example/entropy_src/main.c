#include "honhon.h"
#include "honhon_hal_entropy_src.h"
#include "honhon_hal_uart.h"

static HAL_StatusTypeDef write_text(const UART_HandleTypeDef *uart, const char *text) {
  size_t length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static HAL_StatusTypeDef print_seed(const UART_HandleTypeDef *uart,
                                    const uint32_t seed[HAL_ENTROPY_SRC_SEED_WORDS]) {
  enum { kWordHexDigits = 8 };
  static const uint8_t hex[] = "0123456789abcdef";
  uint8_t line[HAL_ENTROPY_SRC_SEED_WORDS * (kWordHexDigits + 1) + 1];
  size_t length = 0;
  for (size_t i = 0; i < HAL_ENTROPY_SRC_SEED_WORDS; ++i) {
    if (i != 0) {
      line[length++] = ' ';
    }
    for (unsigned digit = 0; digit < kWordHexDigits; ++digit) {
      const unsigned shift = 4 * (kWordHexDigits - 1 - digit);
      line[length++] = hex[(seed[i] >> shift) & 0xfu];
    }
  }
  line[length++] = '\r';
  line[length++] = '\n';
  if (write_text(uart, "Seed (384 bits) = ") != HAL_OK) {
    return HAL_ERROR;
  }
  return HAL_UART_Transmit(uart, line, length);
}

static HAL_StatusTypeDef wait_for_enter(const UART_HandleTypeDef *uart, bool *skip_lf) {
  uint8_t byte;
  while (HAL_UART_Receive(uart, &byte, 1) == HAL_OK) {
    if (byte == '\n' && *skip_lf) {
      *skip_lf = false;
      continue;
    }
    *skip_lf = byte == '\r';
    if (byte == '\r' || byte == '\n') {
      return write_text(uart, "\r\n");
    }
  }
  return HAL_ERROR;
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = HONHON_UART0_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = HONHON_UART_BAUD,
  };
  const ENTROPY_SRC_HandleTypeDef entropy = {
      .Instance = HONHON_ENTROPY_SRC_BASE,
      .RouteToSoftware = true,
  };
  if (HAL_UART_Init(&uart) != HAL_OK ||
      write_text(&uart, "Entropy source UART demo\r\n"
                         "Press Enter to read the next conditioned seed.\r\n") != HAL_OK) {
    return 1;
  }
  if (HAL_ENTROPY_SRC_Init(&entropy) != HAL_OK) {
    write_text(&uart, "ERROR: entropy source initialization failed.\r\n");
    return 1;
  }

  bool skip_lf = false;
  for (;;) {
    uint32_t seed[HAL_ENTROPY_SRC_SEED_WORDS];
    const HAL_StatusTypeDef status = HAL_ENTROPY_SRC_ReadSeed(&entropy, seed);
    if (status != HAL_OK) {
      write_text(&uart, status == HAL_TIMEOUT ? "ERROR: waiting for entropy timed out.\r\n"
                                              : "ERROR: entropy source read failed.\r\n");
      return 1;
    }
    if (print_seed(&uart, seed) != HAL_OK || write_text(&uart, "entropy> ") != HAL_OK ||
        wait_for_enter(&uart, &skip_lf) != HAL_OK) {
      return 1;
    }
  }
}
