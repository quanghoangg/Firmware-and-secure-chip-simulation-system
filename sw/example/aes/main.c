#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "honhon.h"
#include "honhon_hal_uart.h"
#include "hw/top/aes_regs.h"
#include "hw/top/csrng_regs.h"
#include "hw/top/edn_regs.h"
#include "hw/top/entropy_src_regs.h"
#include "sw/device/lib/base/mmio.h"
#include "sw/device/lib/base/multibits.h"

enum {
  kBlockBytes = 16,
  kMaxMessageBytes = 256,
  kHexPrefixBytes = 4,
  kLineCapacity = kHexPrefixBytes + 2 * kMaxMessageBytes,
  kPollLimit = 200000,
  // CSRNG commands with entropy_src enabled and no extra seed words.
  kCsrngInstantiate = 0x901,
  kCsrngReseed = 0x902,
  kCsrngGenerateOneBlock = 0x1903,
};

static const uint8_t kDemoKey[kBlockBytes] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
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
      if (*length > 0) {
        do {
          --*length;
        } while (*length > 0 && (line[*length] & 0xc0u) == 0x80u);
        if (!write_text(uart, "\b \b")) {
          return kUartError;
        }
      }
    } else if (byte >= ' ' || byte == '\t') {
      if (*length == kLineCapacity) {
        too_long = true;
      } else {
        line[(*length)++] = byte;
        if (HAL_UART_Transmit(uart, &byte, 1) != HAL_OK) {
          return kUartError;
        }
      }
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

static bool edn_wait(mmio_region_t edn, unsigned bit) {
  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t status = mmio_region_read32(edn, EDN_SW_CMD_STS_REG_OFFSET);
    if (bitfield_bit32_read(status, bit)) {
      return true;
    }
  }
  return false;
}

static bool init_entropy(void) {
  const mmio_region_t entropy_src = mmio_region_from_addr(HONHON_ENTROPY_SRC_BASE);
  const mmio_region_t csrng = mmio_region_from_addr(HONHON_CSRNG_BASE);
  const mmio_region_t edn = mmio_region_from_addr(HONHON_EDN_BASE);

  // Enable conditioning and keep the FIPS flags false for simulated noise.
  const uint32_t entropy_config = bitfield_field32_write(
      ENTROPY_SRC_CONF_REG_RESVAL, ENTROPY_SRC_CONF_FIPS_ENABLE_FIELD,
      kMultiBitBool4True);
  mmio_region_write32(entropy_src, ENTROPY_SRC_CONF_REG_OFFSET, entropy_config);
  mmio_region_write32(entropy_src, ENTROPY_SRC_MODULE_ENABLE_REG_OFFSET,
                      kMultiBitBool4True);
  const uint32_t csrng_control = bitfield_field32_write(
      CSRNG_CTRL_REG_RESVAL, CSRNG_CTRL_ENABLE_FIELD, kMultiBitBool4True);
  mmio_region_write32(csrng, CSRNG_CTRL_REG_OFFSET, csrng_control);

  // In auto mode EDN requests fresh random blocks as AES consumes them.
  const uint32_t fifo_reset = bitfield_field32_write(
      EDN_CTRL_REG_RESVAL, EDN_CTRL_CMD_FIFO_RST_FIELD, kMultiBitBool4True);
  mmio_region_write32(edn, EDN_CTRL_REG_OFFSET, fifo_reset);
  mmio_region_write32(edn, EDN_CTRL_REG_OFFSET, EDN_CTRL_REG_RESVAL);
  mmio_region_write32(edn, EDN_RESEED_CMD_REG_OFFSET, kCsrngReseed);
  mmio_region_write32(edn, EDN_GENERATE_CMD_REG_OFFSET, kCsrngGenerateOneBlock);
  mmio_region_write32(edn, EDN_MAX_NUM_REQS_BETWEEN_RESEEDS_REG_OFFSET, 4);
  uint32_t edn_control = bitfield_field32_write(
      EDN_CTRL_REG_RESVAL, EDN_CTRL_AUTO_REQ_MODE_FIELD, kMultiBitBool4True);
  edn_control = bitfield_field32_write(edn_control, EDN_CTRL_EDN_ENABLE_FIELD,
                                      kMultiBitBool4True);
  mmio_region_write32(edn, EDN_CTRL_REG_OFFSET, edn_control);

  if (!edn_wait(edn, EDN_SW_CMD_STS_CMD_RDY_BIT)) {
    return false;
  }
  mmio_region_write32(edn, EDN_SW_CMD_REQ_REG_OFFSET, kCsrngInstantiate);
  if (!edn_wait(edn, EDN_SW_CMD_STS_CMD_ACK_BIT)) {
    return false;
  }
  const uint32_t status = mmio_region_read32(edn, EDN_SW_CMD_STS_REG_OFFSET);
  return bitfield_field32_read(status, EDN_SW_CMD_STS_CMD_STS_FIELD) == 0;
}

static bool aes_wait(mmio_region_t aes, unsigned bit) {
  const uint32_t alerts = (1u << AES_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT) |
                          (1u << AES_STATUS_ALERT_FATAL_FAULT_BIT);
  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t status = mmio_region_read32(aes, AES_STATUS_REG_OFFSET);
    if ((status & alerts) != 0) {
      return false;
    }
    if (bitfield_bit32_read(status, bit)) {
      return true;
    }
  }
  return false;
}

static uint32_t load_word(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static bool init_aes(mmio_region_t aes) {
  if (!aes_wait(aes, AES_STATUS_IDLE_BIT)) {
    return false;
  }
  mmio_region_write32_shadowed(
      aes, AES_CTRL_AUX_SHADOWED_REG_OFFSET,
      1u << AES_CTRL_AUX_SHADOWED_KEY_TOUCH_FORCES_RESEED_BIT);
  mmio_region_write32(aes, AES_CTRL_AUX_REGWEN_REG_OFFSET, 0);

  // Zero MANUAL_OPERATION selects automatic start after all four input writes.
  uint32_t control = bitfield_field32_write(
      0, AES_CTRL_SHADOWED_OPERATION_FIELD, AES_CTRL_SHADOWED_OPERATION_VALUE_AES_ENC);
  control = bitfield_field32_write(control, AES_CTRL_SHADOWED_MODE_FIELD,
                                   AES_CTRL_SHADOWED_MODE_VALUE_AES_ECB);
  control = bitfield_field32_write(control, AES_CTRL_SHADOWED_KEY_LEN_FIELD,
                                   AES_CTRL_SHADOWED_KEY_LEN_VALUE_AES_128);
  control = bitfield_field32_write(control, AES_CTRL_SHADOWED_PRNG_RESEED_RATE_FIELD,
                                   AES_CTRL_SHADOWED_PRNG_RESEED_RATE_VALUE_PER_1);
  mmio_region_write32_shadowed(aes, AES_CTRL_SHADOWED_REG_OFFSET, control);
  if (!aes_wait(aes, AES_STATUS_IDLE_BIT)) {
    return false;
  }

  for (size_t word = 0; word < AES_KEY_SHARE0_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    const uint32_t value = offset < sizeof(kDemoKey) ? load_word(kDemoKey + offset) : 0;
    mmio_region_write32(aes, AES_KEY_SHARE0_0_REG_OFFSET + offset, value);
  }
  // A zero second share is sufficient for this public demo key.
  for (size_t word = 0; word < AES_KEY_SHARE1_MULTIREG_COUNT; ++word) {
    mmio_region_write32(aes, AES_KEY_SHARE1_0_REG_OFFSET + word * sizeof(uint32_t), 0);
  }
  return true;
}

static bool aes_encrypt_block(mmio_region_t aes, uint8_t block[kBlockBytes]) {
  if (!aes_wait(aes, AES_STATUS_INPUT_READY_BIT)) {
    return false;
  }
  for (size_t word = 0; word < AES_DATA_IN_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    mmio_region_write32(aes, AES_DATA_IN_0_REG_OFFSET + offset, load_word(block + offset));
  }

  if (!aes_wait(aes, AES_STATUS_OUTPUT_VALID_BIT)) {
    return false;
  }
  for (size_t word = 0; word < AES_DATA_OUT_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    const uint32_t value = mmio_region_read32(aes, AES_DATA_OUT_0_REG_OFFSET + offset);
    for (size_t byte = 0; byte < sizeof(uint32_t); ++byte) {
      block[offset + byte] = (uint8_t)(value >> (8 * byte));
    }
  }
  return true;
}

static bool print_blocks_hex(const UART_HandleTypeDef *uart, const char *label,
                             const uint8_t *bytes, size_t block_count) {
  static const char hex[] = "0123456789abcdef";
  if (!write_text(uart, label)) {
    return false;
  }
  for (size_t block = 0; block < block_count; ++block) {
    uint8_t digits[2 * kBlockBytes];
    for (size_t i = 0; i < kBlockBytes; ++i) {
      const uint8_t byte = bytes[block * kBlockBytes + i];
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

static bool encrypt_message(const UART_HandleTypeDef *uart, mmio_region_t aes,
                            uint8_t *message, size_t length) {
  // An empty text line is still a valid all-zero demo block.
  const size_t block_count = length == 0 ? 1 : (length + kBlockBytes - 1) / kBlockBytes;
  for (size_t i = length; i < block_count * kBlockBytes; ++i) {
    message[i] = 0;
  }

  for (size_t i = 0; i < block_count; ++i) {
    uint8_t *block = message + i * kBlockBytes;
    // The UART HAL finishes transmitting the header before the VP prints the trace.
    if (!write_text(uart, "Block ") || !write_number(uart, i + 1) ||
        !write_text(uart, "/") || !write_number(uart, block_count) ||
        !write_text(uart, "\r\n") || !print_blocks_hex(uart, "Plaintext  ", block, 1)) {
      return false;
    }
    if (!aes_encrypt_block(aes, block)) {
      write_text(uart, "ERROR: AES alert or timeout.\r\n");
      return false;
    }
  }
  return print_blocks_hex(uart, "Ciphertext ", message, block_count);
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = HONHON_UART0_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = HONHON_UART_BAUD,
  };
  if (HAL_UART_Init(&uart) != HAL_OK ||
      !write_text(&uart, "AES-128 ECB round trace\r\n"
                         "Enter up to 256 bytes as text or hex:<pairs of digits>.\r\n") ||
      !print_blocks_hex(&uart, "Demo key   ", kDemoKey, 1)) {
    return 1;
  }

  const mmio_region_t aes = mmio_region_from_addr(HONHON_AES_BASE);
  if (!init_entropy() || !init_aes(aes)) {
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

    if (!encrypt_message(&uart, aes, line, length)) {
      return 1;
    }
  }
}
