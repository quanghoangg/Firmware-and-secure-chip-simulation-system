#include "cccd.h"
#include "cccd_hal_csrng.h"
#include "cccd_hal_edn.h"
#include "cccd_hal_entropy_src.h"
#include "cccd_hal_otbn.h"
#include "cccd_hal_uart.h"
#include "p256_vector.h"

static HAL_StatusTypeDef write_text(const UART_HandleTypeDef *uart, const char *text) {
  size_t length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static HAL_StatusTypeDef verify(const UART_HandleTypeDef *uart, const OTBN_HandleTypeDef *otbn,
                                bool change_digest) {
  if (HAL_OTBN_Load(otbn, kP256Imem, sizeof(kP256Imem) / sizeof(kP256Imem[0]),
                    kP256Dmem, sizeof(kP256Dmem) / sizeof(kP256Dmem[0])) != HAL_OK) {
    return write_text(uart, "OTBN load failed.\r\n");
  }
  if (change_digest) {
    const uint32_t digest_word = kP256Dmem[kP256DigestOffset / sizeof(uint32_t)] ^ 1u;
    if (HAL_OTBN_WriteData(otbn, kP256DigestOffset, &digest_word, 1) != HAL_OK) {
      return write_text(uart, "OTBN digest write failed.\r\n");
    }
  }
  uint32_t result, recovered_r[8];
  if (HAL_OTBN_Execute(otbn) != HAL_OK ||
      HAL_OTBN_ReadData(otbn, kP256StatusOffset, &result, 1) != HAL_OK ||
      HAL_OTBN_ReadData(otbn, kP256RecoveredROffset, recovered_r, 8) != HAL_OK) {
    return write_text(uart, "OTBN execution failed.\r\n");
  }

  // The OpenTitan app reports hardened true when inputs and arithmetic pass
  // its checks. ECDSA also requires the recovered scalar to match signature R.
  bool valid = result == 0x739;
  for (size_t i = 0; i < sizeof(recovered_r) / sizeof(recovered_r[0]); ++i) {
    valid &= recovered_r[i] == kP256Dmem[kP256SignatureROffset / sizeof(uint32_t) + i];
  }
  return write_text(uart, valid ? "ECDSA-P256: signature VALID\r\n"
                                : "ECDSA-P256: signature INVALID\r\n");
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = CCCD_UART0_BASE, .ClockHz = SystemCoreClock, .BaudRate = CCCD_UART_BAUD,
  };
  const OTBN_HandleTypeDef otbn = {.Instance = CCCD_OTBN_BASE};
  const ENTROPY_SRC_HandleTypeDef entropy = {.Instance = CCCD_ENTROPY_SRC_BASE};
  const CSRNG_HandleTypeDef csrng = {.Instance = CCCD_CSRNG_BASE};
  const EDN_HandleTypeDef edn = {
      .Instance = CCCD_EDN_BASE, .GenerateBlocks = 4, .RequestsBetweenReseeds = 4,
  };
  if (HAL_UART_Init(&uart) != HAL_OK) {
    return 1;
  }
  if (HAL_ENTROPY_SRC_Init(&entropy) != HAL_OK || HAL_CSRNG_Init(&csrng) != HAL_OK ||
      HAL_EDN_Init(&edn) != HAL_OK) {
    write_text(&uart, "OTBN entropy setup failed.\r\n");
    return 1;
  }
  if (write_text(&uart, "OTBN ECDSA-P256. Press Enter for the valid vector or n to change the digest.\r\n"
                        "otbn> ") != HAL_OK) {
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
    if (key == '\r' || key == '\n' || key == 'n') {
      if (write_text(&uart, "\r\n") != HAL_OK || verify(&uart, &otbn, key == 'n') != HAL_OK ||
          write_text(&uart, "otbn> ") != HAL_OK) {
        return 1;
      }
    }
  }
  return 1;
}
