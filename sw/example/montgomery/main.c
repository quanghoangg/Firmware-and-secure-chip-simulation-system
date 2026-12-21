#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../otbn/p256_vector.h"
#include "cccd.h"
#include "cccd_ecdsa_p256.h"
#include "cccd_hal_mont.h"
#include "cccd_hal_uart.h"
#include "vectors.h"

enum {
  kMontName0 = 0x6d6f6465u, /* "mode" */
  kMontName1 = 0x78702020u, /* "xp  " */
};

static uint32_t read_mcycle(void) {
  uint32_t cycles;
  __asm__ volatile("csrr %0, mcycle" : "=r"(cycles));
  return cycles;
}

static bool words_equal(const uint32_t *a, const uint32_t *b, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (a[i] != b[i]) {
      return false;
    }
  }
  return true;
}

static HAL_StatusTypeDef write_text(const UART_HandleTypeDef *uart, const char *text) {
  size_t length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return HAL_UART_Transmit(uart, (const uint8_t *)text, length);
}

static HAL_StatusTypeDef write_hex32(const UART_HandleTypeDef *uart, uint32_t value) {
  static const char kHex[] = "0123456789abcdef";
  uint8_t buffer[8];
  for (size_t i = 0; i < sizeof(buffer); ++i) {
    buffer[i] = (uint8_t)kHex[(value >> (28u - 4u * i)) & 0xfu];
  }
  return HAL_UART_Transmit(uart, buffer, sizeof(buffer));
}

static HAL_StatusTypeDef write_u32_dec(const UART_HandleTypeDef *uart, uint32_t value) {
  uint8_t digits[10];
  size_t count = 0;
  do {
    digits[count++] = (uint8_t)('0' + (value % 10u));
    value /= 10u;
  } while (value != 0);
  while (count > 0) {
    if (HAL_UART_Transmit(uart, &digits[--count], 1) != HAL_OK) {
      return HAL_ERROR;
    }
  }
  return HAL_OK;
}

static HAL_StatusTypeDef write_ascii_be32(const UART_HandleTypeDef *uart, uint32_t word) {
  const uint8_t bytes[4] = {
      (uint8_t)(word >> 24),
      (uint8_t)(word >> 16),
      (uint8_t)(word >> 8),
      (uint8_t)word,
  };
  return HAL_UART_Transmit(uart, bytes, sizeof(bytes));
}

static HAL_StatusTypeDef write_words_be(const UART_HandleTypeDef *uart,
                                        const uint32_t *words, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (write_hex32(uart, words[i]) != HAL_OK) {
      return HAL_ERROR;
    }
  }
  return HAL_OK;
}

static HAL_StatusTypeDef write_words_le(const UART_HandleTypeDef *uart,
                                        const uint32_t words[8]) {
  for (size_t i = 8; i > 0; --i) {
    if (write_hex32(uart, words[i - 1]) != HAL_OK) {
      return HAL_ERROR;
    }
  }
  return HAL_OK;
}

static bool run_modexp_vector(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont,
                              const ModExpVector *vec) {
  uint32_t result[8];
  uint64_t cycles = 0;

  write_text(uart, "[MODEXP] ");
  write_text(uart, vec->name);
  write_text(uart, ": ");

  if (HAL_MONT_ModExp(mont, vec->base, vec->exponent, vec->exponent_words,
                      vec->modulus, vec->modulus_words, result, &cycles) != HAL_OK) {
    write_text(uart, "HAL_ERROR\r\n");
    return false;
  }

  if (words_equal(result, vec->expected, vec->modulus_words)) {
    write_text(uart, "PASS (");
    if ((cycles >> 32) != 0) {
      write_text(uart, "0x");
      write_hex32(uart, (uint32_t)(cycles >> 32));
      write_hex32(uart, (uint32_t)cycles);
    } else {
      write_u32_dec(uart, (uint32_t)cycles);
    }
    write_text(uart, " cycles)\r\n");
    return true;
  }

  write_text(uart, "FAIL\r\n  expected: 0x");
  write_words_be(uart, vec->expected, vec->modulus_words);
  write_text(uart, "\r\n  actual:   0x");
  write_words_be(uart, result, vec->modulus_words);
  write_text(uart, "\r\n");
  return false;
}

static bool run_mul256_vector(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont,
                              const Mul256Vector *vec) {
  uint32_t result[8];
  uint32_t cycles = 0;

  write_text(uart, "[MUL256] ");
  write_text(uart, vec->name);
  write_text(uart, ": ");

  if (HAL_MONT_Mul256(mont, vec->a, vec->b, vec->mod, result, &cycles) != HAL_OK) {
    write_text(uart, "HAL_ERROR\r\n");
    return false;
  }

  if (words_equal(result, vec->expected, 8)) {
    write_text(uart, "PASS (");
    write_u32_dec(uart, cycles);
    write_text(uart, " cycles)\r\n");
    return true;
  }

  write_text(uart, "FAIL\r\n  expected: 0x");
  write_words_le(uart, vec->expected);
  write_text(uart, "\r\n  actual:   0x");
  write_words_le(uart, result);
  write_text(uart, "\r\n");
  return false;
}

static bool run_ecdsa_p256_case(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont,
                                bool corrupt_digest) {
  uint32_t digest[8];
  const uint32_t *const base_digest = &kP256Dmem[kP256DigestOffset / sizeof(uint32_t)];
  for (size_t i = 0; i < 8; ++i) {
    digest[i] = base_digest[i];
  }
  if (corrupt_digest) {
    digest[0] ^= 1u;
  }

  write_text(uart, corrupt_digest ? "[ECDSA-P256] corrupted digest: "
                                  : "[ECDSA-P256] valid OpenTitan vector: ");

  bool valid = false;
  const uint32_t start = read_mcycle();
  const HAL_StatusTypeDef status = CCCD_ECDSA_P256_Verify(
      mont, digest,
      &kP256Dmem[kP256SignatureROffset / sizeof(uint32_t)],
      &kP256Dmem[kP256SignatureSOffset / sizeof(uint32_t)],
      &kP256Dmem[kP256PublicXOffset / sizeof(uint32_t)],
      &kP256Dmem[kP256PublicYOffset / sizeof(uint32_t)],
      &valid);
  const uint32_t elapsed = read_mcycle() - start;

  if (status != HAL_OK) {
    write_text(uart, "HAL_ERROR\r\n");
    return false;
  }

  if (valid == !corrupt_digest) {
    write_text(uart, valid ? "PASS (VALID, " : "PASS (REJECTED, ");
    write_u32_dec(uart, elapsed);
    write_text(uart, " CPU cycles)\r\n");
    return true;
  }

  write_text(uart, valid ? "FAIL (unexpected VALID)\r\n" : "FAIL (unexpected INVALID)\r\n");
  return false;
}

static bool run_ecdsa_offcurve_case(const UART_HandleTypeDef *uart,
                                    const MONT_HandleTypeDef *mont) {
  uint32_t bad_y[8];
  const uint32_t *const pub_y = &kP256Dmem[kP256PublicYOffset / sizeof(uint32_t)];
  for (size_t i = 0; i < 8; ++i) {
    bad_y[i] = pub_y[i];
  }
  bad_y[0] ^= 1u;

  write_text(uart, "[ECDSA-P256] off-curve public key: ");
  bool valid = true;
  const HAL_StatusTypeDef status = CCCD_ECDSA_P256_Verify(
      mont,
      &kP256Dmem[kP256DigestOffset / sizeof(uint32_t)],
      &kP256Dmem[kP256SignatureROffset / sizeof(uint32_t)],
      &kP256Dmem[kP256SignatureSOffset / sizeof(uint32_t)],
      &kP256Dmem[kP256PublicXOffset / sizeof(uint32_t)],
      bad_y, &valid);
  if (status != HAL_OK || valid) {
    write_text(uart, "FAIL\r\n");
    return false;
  }
  write_text(uart, "PASS (REJECTED)\r\n");
  return true;
}

static bool run_all_tests(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont) {
  uint32_t name0 = 0, name1 = 0, version = 0;
  if (HAL_MONT_GetInfo(mont, &name0, &name1, &version) != HAL_OK ||
      name0 != kMontName0 || name1 != kMontName1) {
    write_text(uart, "Montgomery core identification failed.\r\n");
    return false;
  }

  write_text(uart, "Montgomery core: ");
  write_ascii_be32(uart, name0);
  write_ascii_be32(uart, name1);
  write_text(uart, "v");
  write_ascii_be32(uart, version);
  write_text(uart, " + CIOS Mul256\r\n");

  bool all_ok = true;
  for (size_t i = 0; i < sizeof(kModExpVectors) / sizeof(kModExpVectors[0]); ++i) {
    all_ok &= run_modexp_vector(uart, mont, &kModExpVectors[i]);
  }
  for (size_t i = 0; i < sizeof(kMul256Vectors) / sizeof(kMul256Vectors[0]); ++i) {
    all_ok &= run_mul256_vector(uart, mont, &kMul256Vectors[i]);
  }
  all_ok &= run_ecdsa_offcurve_case(uart, mont);
  all_ok &= run_ecdsa_p256_case(uart, mont, false);

  write_text(uart, all_ok ? "MONTGOMERY PASS\r\n" : "MONTGOMERY FAIL\r\n");
  return all_ok;
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = CCCD_UART1_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  const MONT_HandleTypeDef mont = {.Instance = CCCD_MONT_BASE};

  if (HAL_UART_Init(&uart) != HAL_OK) {
    return 1;
  }

  run_all_tests(&uart, &mont);
  write_text(&uart, "Press Enter to rerun, n for corrupted ECDSA, m for 128-bit modexp.\r\nmont> ");

  bool skip_lf = false;
  uint8_t key;
  while (HAL_UART_Receive(&uart, &key, 1) == HAL_OK) {
    if (key == '\n' && skip_lf) {
      skip_lf = false;
      continue;
    }
    skip_lf = key == '\r';
    if (key == '\r' || key == '\n') {
      write_text(&uart, "\r\n");
      run_all_tests(&uart, &mont);
      write_text(&uart, "mont> ");
    } else if (key == 'n') {
      write_text(&uart, "\r\n");
      run_ecdsa_p256_case(&uart, &mont, true);
      write_text(&uart, "mont> ");
    } else if (key == 'm') {
      write_text(&uart, "\r\n");
      run_modexp_vector(&uart, &mont, &kModExp128Vector);
      write_text(&uart, "mont> ");
    }
  }
  return 1;
}
