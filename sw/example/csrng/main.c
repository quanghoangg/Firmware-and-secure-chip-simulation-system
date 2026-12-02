#include "honhon.h"
#include "honhon_hal_csrng.h"
#include "honhon_hal_entropy_src.h"
#include "honhon_hal_uart.h"

static HAL_StatusTypeDef write_text(const UART_HandleTypeDef *uart, const char *text) {
  size_t length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static HAL_StatusTypeDef generate_block(const CSRNG_HandleTypeDef *csrng,
                                        const UART_HandleTypeDef *uart) {
  uint32_t words[HAL_CSRNG_BLOCK_WORDS];
  HAL_StatusTypeDef status = HAL_CSRNG_Generate(csrng, words, HAL_CSRNG_BLOCK_WORDS);
  if (status != HAL_OK) {
    write_text(uart, "ERROR: CSRNG generate failed.\r\n");
    return status;
  }

  static const uint8_t hex[] = "0123456789abcdef";
  enum { kHexDigits = 8 };
  uint8_t line[HAL_CSRNG_BLOCK_WORDS * (kHexDigits + 1) + 1];
  size_t length = 0;
  for (size_t i = 0; i < HAL_CSRNG_BLOCK_WORDS; ++i) {
    if (i != 0) {
      line[length++] = ' ';
    }
    for (unsigned digit = 0; digit < kHexDigits; ++digit) {
      unsigned shift = 4 * (kHexDigits - 1 - digit);
      line[length++] = hex[(words[i] >> shift) & 0xfu];
    }
  }
  line[length++] = '\r';
  line[length++] = '\n';
  if (write_text(uart, "Random (128 bits) = ") != HAL_OK) {
    return HAL_ERROR;
  }
  return HAL_UART_Transmit(uart, line, length);
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = HONHON_UART0_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = HONHON_UART_BAUD,
  };
  const ENTROPY_SRC_HandleTypeDef entropy = {
      .Instance = HONHON_ENTROPY_SRC_BASE,
      .RouteToSoftware = false,
  };
  const CSRNG_HandleTypeDef csrng = {
      .Instance = HONHON_CSRNG_BASE,
      .EnableSoftwareApp = true,
  };
  if (HAL_UART_Init(&uart) != HAL_OK) {
    return 1;
  }
  if (HAL_ENTROPY_SRC_Init(&entropy) != HAL_OK || HAL_CSRNG_Init(&csrng) != HAL_OK) {
    write_text(&uart, "ERROR: entropy source or CSRNG initialization failed.\r\n");
    return 1;
  }
  if (HAL_CSRNG_Instantiate(&csrng) != HAL_OK) {
    write_text(&uart, "ERROR: CSRNG instantiate failed.\r\n");
    return 1;
  }
  if (write_text(&uart, "CSRNG ready. Press Enter to generate 128 bits or r to reseed.\r\n") != HAL_OK ||
      generate_block(&csrng, &uart) != HAL_OK || write_text(&uart, "csrng> ") != HAL_OK) {
    return 1;
  }

  bool skip_lf = false;
  uint8_t key;
  while (HAL_UART_Receive(&uart, &key, 1) == HAL_OK) {
    if (key == '\n' && skip_lf) {
      skip_lf = false;
      continue;
    }
    skip_lf = key == '\r';
    if (key == '\r' || key == '\n') {
      if (write_text(&uart, "\r\n") != HAL_OK || generate_block(&csrng, &uart) != HAL_OK) {
        return 1;
      }
    } else if (key == 'r') {
      if (write_text(&uart, "r\r\n") != HAL_OK) {
        return 1;
      }
      if (HAL_CSRNG_Reseed(&csrng) != HAL_OK) {
        write_text(&uart, "ERROR: CSRNG reseed failed.\r\n");
        return 1;
      }
      if (write_text(&uart, "Reseeded from ENTROPY_SRC.\r\n") != HAL_OK) {
        return 1;
      }
    } else {
      continue;
    }
    if (write_text(&uart, "csrng> ") != HAL_OK) {
      return 1;
    }
  }
  return 1;
}
