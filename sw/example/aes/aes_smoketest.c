// AES-256-ECB smoke test for the honhon SoC simulator.
// The key and data below are the first NIST SP 800-38A AES-256 ECB test block.

#include <stdbool.h>
#include <stdint.h>

#include "honhon.h"
#include "honhon_hal_aes.h"
#include "honhon_hal_uart.h"

static const uint32_t kKey[8] = {
    0x10eb3d60, 0xbe71ca15, 0xf0ae732b, 0x81777d85,
    0x072c351f, 0xd708613b, 0xa310982d, 0xf4df1409,
};

static const dif_aes_data_t kPlaintext = {
    .data = {0xe2bec16b, 0x969f402e, 0x117e3de9, 0x2a179373},
};

static const dif_aes_data_t kExpectedCiphertext = {
    .data = {0xbdd1eef3, 0x3ca0d2b5, 0x7e5a4b06, 0xf881b13d},
};

static HAL_StatusTypeDef uart_write(const UART_HandleTypeDef *uart,
                                    const char *text, size_t length) {
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static bool data_matches(const dif_aes_data_t *actual,
                         const dif_aes_data_t *expected) {
  for (size_t i = 0; i < 4; ++i) {
    if (actual->data[i] != expected->data[i]) {
      return false;
    }
  }
  return true;
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = HONHON_UART0_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = HONHON_UART_BAUD,
  };
  if (HAL_UART_Init(&uart) != HAL_OK) {
    return 1;
  }

  static const char kBanner[] = "honhon AES-256-ECB smoke test\r\n";
  if (uart_write(&uart, kBanner, sizeof(kBanner) - 1) != HAL_OK) {
    return 1;
  }

  // This is a public test key. The zero second share is suitable only for
  // this functional simulation test, not for protecting a production key.
  AES_HandleTypeDef aes = {
      .Instance = HONHON_AES_BASE,
      .TimeoutPolls = 1000000,
  };
  if (HAL_AES_Init(&aes) != HAL_AES_OK || HAL_AES_Reset(&aes) != HAL_AES_OK) {
    static const char kInitFailure[] = "AES initialization failed\r\n";
    (void)uart_write(&uart, kInitFailure, sizeof(kInitFailure) - 1);
    return 1;
  }

  dif_aes_key_share_t key = {0};
  for (size_t i = 0; i < 8; ++i) {
    key.share0[i] = kKey[i];
  }

  const dif_aes_transaction_t transaction = {
      .operation = kDifAesOperationEncrypt,
      .mode = kDifAesModeEcb,
      .key_len = kDifAesKey256,
      .manual_operation = kDifAesManualOperationAuto,
      .key_provider = kDifAesKeySoftwareProvided,
      .mask_reseeding = kDifAesReseedPerBlock,
      .reseed_on_key_change = false,
      .force_masks = false,
      .keep_start_trigger_high = false,
      .ctrl_aux_lock = false,
  };

  HAL_AES_StatusTypeDef aes_status =
      HAL_AES_Start(&aes, &transaction, &key, NULL);
  dif_aes_data_t ciphertext = {0};
  if (aes_status == HAL_AES_OK) {
    aes_status = HAL_AES_ProcessBlock(&aes, &kPlaintext, &ciphertext);
  }

  // End the transaction on both success and processing failure where possible.
  HAL_AES_StatusTypeDef end_status = HAL_AES_End(&aes);
  bool passed = aes_status == HAL_AES_OK && end_status == HAL_AES_OK &&
                data_matches(&ciphertext, &kExpectedCiphertext);

  static const char kPass[] = "AES test: PASS\r\n";
  static const char kFail[] = "AES test: FAIL\r\n";
  const char *result = passed ? kPass : kFail;
  size_t result_length = passed ? sizeof(kPass) - 1 : sizeof(kFail) - 1;
  (void)uart_write(&uart, result, result_length);

  return passed ? 0 : 1;
}
