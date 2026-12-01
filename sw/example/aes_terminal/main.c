#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "honhon.h"
#include "honhon_hal_aes.h"
#include "honhon_hal_uart.h"

enum {
  kBlockBytes = 16,
  kMaxBlocks = 16,  // Tối đa 16 blocks = 256 bytes (512 ký tự Hex)
  kMaxInputHexChars = (kMaxBlocks - 1) * kBlockBytes * 2,  // 480 ký tự Hex
};

static const uint32_t kKey[8] = {
    0x10eb3d60, 0xbe71ca15, 0xf0ae732b, 0x81777d85,
    0x072c351f, 0xd708613b, 0xa310982d, 0xf4df1409,
};

static HAL_StatusTypeDef write_text(const UART_HandleTypeDef *uart,
                                    const char *text, size_t length) {
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static int hex_value(uint8_t character) {
  if (character >= '0' && character <= '9') {
    return character - '0';
  }
  if (character >= 'a' && character <= 'f') {
    return character - 'a' + 10;
  }
  if (character >= 'A' && character <= 'F') {
    return character - 'A' + 10;
  }
  return -1;
}

// 1. Chuyển Hex -> Mảng byte + Thêm PKCS#7 Padding (chiều mã hóa)
static bool hex_to_padded_bytes(const char *hex, size_t hex_len,
                                uint8_t *out_bytes, size_t *out_total_bytes) {
  if (hex_len % 2 != 0) {
    return false;
  }

  const size_t raw_bytes = hex_len / 2;
  for (size_t i = 0; i < raw_bytes; ++i) {
    const int high = hex_value((uint8_t)hex[i * 2]);
    const int low = hex_value((uint8_t)hex[i * 2 + 1]);
    if (high < 0 || low < 0) {
      return false;
    }
    out_bytes[i] = (uint8_t)((high << 4) | low);
  }

  const uint8_t pad_len = (uint8_t)(kBlockBytes - (raw_bytes % kBlockBytes));
  for (size_t i = 0; i < pad_len; ++i) {
    out_bytes[raw_bytes + i] = pad_len;
  }

  *out_total_bytes = raw_bytes + pad_len;
  return true;
}

// 2. Cắt bỏ PKCS#7 Padding sau khi giải mã để lấy lại độ dài gốc (chiều giải mã)
static bool pkcs7_unpad(const uint8_t *padded_bytes, size_t total_bytes,
                        size_t *out_raw_bytes) {
  if (total_bytes == 0 || total_bytes % kBlockBytes != 0) {
    return false;
  }

  const uint8_t pad_len = padded_bytes[total_bytes - 1];
  // Giá trị padding hợp lệ phải nằm trong khoảng [1..16]
  if (pad_len == 0 || pad_len > kBlockBytes || pad_len > total_bytes) {
    return false;
  }

  // Kiểm tra tất cả các byte đệm ở cuối có bằng đúng pad_len hay không
  for (size_t i = 0; i < pad_len; ++i) {
    if (padded_bytes[total_bytes - 1 - i] != pad_len) {
      return false;
    }
  }

  *out_raw_bytes = total_bytes - pad_len;
  return true;
}

static void bytes_to_aes_block(const uint8_t bytes[kBlockBytes],
                               dif_aes_data_t *block) {
  for (size_t word = 0; word < 4; ++word) {
    uint32_t value = 0;
    for (size_t byte = 0; byte < 4; ++byte) {
      value |= (uint32_t)bytes[word * 4 + byte] << (byte * 8);
    }
    block->data[word] = value;
  }
}

// In mảng byte độ dài bất kỳ ra terminal dưới dạng Hex
static HAL_StatusTypeDef write_bytes_as_hex(const UART_HandleTypeDef *uart,
                                            const uint8_t *bytes,
                                            size_t length) {
  static const char kHexDigits[] = "0123456789abcdef";
  char hex_pair[2];
  for (size_t i = 0; i < length; ++i) {
    hex_pair[0] = kHexDigits[bytes[i] >> 4];
    hex_pair[1] = kHexDigits[bytes[i] & 0xf];
    if (write_text(uart, hex_pair, 2) != HAL_OK) {
      return HAL_ERROR;
    }
  }
  return HAL_OK;
}

// Hàm dùng chung cho cả Mã hóa (kDifAesOperationEncrypt) và Giải mã (kDifAesOperationDecrypt)
static HAL_AES_StatusTypeDef process_buffer_ecb(AES_HandleTypeDef *aes,
                                                dif_aes_operation_t operation,
                                                const uint8_t *input,
                                                size_t total_bytes,
                                                uint8_t *output) {
  dif_aes_key_share_t key = {0};
  for (size_t i = 0; i < 8; ++i) {
    key.share0[i] = kKey[i];
  }

  const dif_aes_transaction_t transaction = {
      .operation = operation,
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

  HAL_AES_StatusTypeDef result = HAL_AES_Start(aes, &transaction, &key, NULL);
  if (result == HAL_AES_OK) {
    const size_t num_blocks = total_bytes / kBlockBytes;
    for (size_t b = 0; b < num_blocks; ++b) {
      dif_aes_data_t in_block;
      dif_aes_data_t out_block;
      bytes_to_aes_block(&input[b * kBlockBytes], &in_block);

      result = HAL_AES_ProcessBlock(aes, &in_block, &out_block);
      if (result != HAL_AES_OK) {
        break;
      }

      for (size_t word = 0; word < 4; ++word) {
        for (size_t byte = 0; byte < 4; ++byte) {
          output[b * kBlockBytes + word * 4 + byte] =
              (uint8_t)(out_block.data[word] >> (byte * 8));
        }
      }
    }
  }

  if (aes->TransactionActive) {
    const HAL_AES_StatusTypeDef end_result = HAL_AES_End(aes);
    if (result == HAL_AES_OK) {
      result = end_result;
    }
  }
  return result;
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

  static const char kBanner[] =
      "honhon AES-256-ECB Encrypt + Decrypt + PKCS#7 Test\r\n"
      "Enter hex plaintext (even length, up to 480 hex chars):\r\n";
  if (write_text(&uart, kBanner, sizeof(kBanner) - 1) != HAL_OK) {
    return 1;
  }

  AES_HandleTypeDef aes = {
      .Instance = HONHON_AES_BASE,
      .TimeoutPolls = 1000000,
  };
  if (HAL_AES_Init(&aes) != HAL_AES_OK || HAL_AES_Reset(&aes) != HAL_OK) {
    static const char kInitError[] = "AES initialization failed\r\n";
    (void)write_text(&uart, kInitError, sizeof(kInitError) - 1);
    return 1;
  }

  char line[kMaxInputHexChars];
  uint8_t padded_buf[kMaxBlocks * kBlockBytes];
  uint8_t cipher_buf[kMaxBlocks * kBlockBytes];
  uint8_t decrypted_buf[kMaxBlocks * kBlockBytes];

  size_t length = 0;
  bool skip_lf = false;
  static const char kPrompt[] = "plaintext> ";
  if (write_text(&uart, kPrompt, sizeof(kPrompt) - 1) != HAL_OK) {
    return 1;
  }

  uint8_t character;
  while (HAL_UART_Receive(&uart, &character, 1) == HAL_OK) {
    if (character == '\n' && skip_lf) {
      skip_lf = false;
      continue;
    }
    skip_lf = character == '\r';

    if (character == '\r' || character == '\n') {
      if (write_text(&uart, "\r\n", 2) != HAL_OK) {
        return 1;
      }
      if (length == 0) {
        // Bỏ qua dòng trống
      } else if (length % 2 != 0) {
        static const char kOddError[] =
            "Error: Hex length must be even (2 chars per byte).\r\n";
        if (write_text(&uart, kOddError, sizeof(kOddError) - 1) != HAL_OK) {
          return 1;
        }
      } else {
        size_t total_bytes = 0;
        if (!hex_to_padded_bytes(line, length, padded_buf, &total_bytes)) {
          static const char kHexError[] = "Input must contain only hex.\r\n";
          if (write_text(&uart, kHexError, sizeof(kHexError) - 1) != HAL_OK) {
            return 1;
          }
        } else {
          // BƯỚC 1: Mã hóa (Encrypt)
          HAL_AES_StatusTypeDef result = process_buffer_ecb(
              &aes, kDifAesOperationEncrypt, padded_buf, total_bytes, cipher_buf);

          if (result == HAL_AES_OK) {
            static const char kCipherLabel[] = "Ciphertext: ";
            if (write_text(&uart, kCipherLabel, sizeof(kCipherLabel) - 1) != HAL_OK ||
                write_bytes_as_hex(&uart, cipher_buf, total_bytes) != HAL_OK ||
                write_text(&uart, "\r\n", 2) != HAL_OK) {
              return 1;
            }

            // BƯỚC 2: Giải mã (Decrypt)
            result = process_buffer_ecb(
                &aes, kDifAesOperationDecrypt, cipher_buf, total_bytes, decrypted_buf);

            size_t recovered_bytes = 0;
            if (result == HAL_AES_OK &&
                pkcs7_unpad(decrypted_buf, total_bytes, &recovered_bytes)) {
              // BƯỚC 3: In dữ liệu đã cắt padding (độ dài bằng y hệt đầu vào)
              static const char kDecryptLabel[] = "Decrypted : ";
              if (write_text(&uart, kDecryptLabel, sizeof(kDecryptLabel) - 1) != HAL_OK ||
                  write_bytes_as_hex(&uart, decrypted_buf, recovered_bytes) != HAL_OK ||
                  write_text(&uart, "\r\n", 2) != HAL_OK) {
                return 1;
              }
            } else {
              static const char kUnpadError[] = "Decrypt/Unpad failed\r\n";
              if (write_text(&uart, kUnpadError, sizeof(kUnpadError) - 1) != HAL_OK) {
                return 1;
              }
            }
          } else {
            static const char kAesError[] = "AES operation failed\r\n";
            if (write_text(&uart, kAesError, sizeof(kAesError) - 1) != HAL_OK) {
              return 1;
            }
          }
        }
      }
      length = 0;
      if (write_text(&uart, kPrompt, sizeof(kPrompt) - 1) != HAL_OK) {
        return 1;
      }
    } else if ((character == '\b' || character == 0x7f) && length > 0) {
      --length;
      if (write_text(&uart, "\b \b", 3) != HAL_OK) {
        return 1;
      }
    } else if (hex_value(character) >= 0) {
      if (length < kMaxInputHexChars) {
        line[length++] = (char)character;
        if (HAL_UART_Transmit(&uart, &character, 1) != HAL_OK) {
          return 1;
        }
      } else if (write_text(&uart, "\a", 1) != HAL_OK) {
        return 1;
      }
    }
  }
  return 1;
}