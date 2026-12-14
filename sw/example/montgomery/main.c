#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../otbn/p256_vector.h"
#include "cccd.h"
#include "cccd_ecdsa_p256.h"
#include "cccd_hal_mont.h"
#include "cccd_hal_uart.h"

static uint32_t read_mcycle(void) {
  uint32_t cycles;
  __asm__ volatile("csrr %0, mcycle" : "=r"(cycles));
  return cycles;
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

typedef struct {
  const char *name;
  const uint32_t *base;
  const uint32_t *exponent;
  size_t exponent_words;
  const uint32_t *modulus;
  const uint32_t *expected;
  size_t modulus_words;
} ModExpVector;

static bool run_modexp_vector(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont,
                              const ModExpVector *vec) {
  uint32_t result[8];
  uint64_t cycles = 0;

  write_text(uart, "[MODEXP] ");
  write_text(uart, vec->name);
  write_text(uart, ": ");

  const HAL_StatusTypeDef status =
      HAL_MONT_ModExp(mont, vec->base, vec->exponent, vec->exponent_words,
                      vec->modulus, vec->modulus_words, result, &cycles);
  if (status != HAL_OK) {
    write_text(uart, "HAL_ERROR\r\n");
    return false;
  }

  bool ok = true;
  for (size_t i = 0; i < vec->modulus_words; ++i) {
    if (result[i] != vec->expected[i]) {
      ok = false;
    }
  }

  if (ok) {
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

static bool run_mul256_case(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont,
                            const char *name, const uint32_t a[8], const uint32_t b[8],
                            const uint32_t mod[8], const uint32_t expected[8]) {
  uint32_t result[8];
  uint32_t cycles = 0;

  write_text(uart, "[MUL256] ");
  write_text(uart, name);
  write_text(uart, ": ");

  if (HAL_MONT_Mul256(mont, a, b, mod, result, &cycles) != HAL_OK) {
    write_text(uart, "HAL_ERROR\r\n");
    return false;
  }

  bool ok = true;
  for (size_t i = 0; i < 8; ++i) {
    if (result[i] != expected[i]) {
      ok = false;
    }
  }

  if (ok) {
    write_text(uart, "PASS (");
    write_u32_dec(uart, cycles);
    write_text(uart, " cycles)\r\n");
    return true;
  }

  write_text(uart, "FAIL\r\n  expected: 0x");
  write_words_le(uart, expected);
  write_text(uart, "\r\n  actual:   0x");
  write_words_le(uart, result);
  write_text(uart, "\r\n");
  return false;
}

static bool run_mul256_tests(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont) {
  static const uint32_t kP256P[8] = {
      0xffffffffu, 0xffffffffu, 0xffffffffu, 0x00000000u,
      0x00000000u, 0x00000000u, 0x00000001u, 0xffffffffu,
  };
  static const uint32_t kP256N[8] = {
      0xfc632551u, 0xf3b9cac2u, 0xa7179e84u, 0xbce6faadu,
      0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu,
  };
  static const uint32_t kGx[8] = {
      0xd898c296u, 0xf4a13945u, 0x2deb33a0u, 0x77037d81u,
      0x63a440f2u, 0xf8bce6e5u, 0xe12c4247u, 0x6b17d1f2u,
  };
  static const uint32_t kGy[8] = {
      0x37bf51f5u, 0xcbb64068u, 0x6b315eceu, 0x2bce3357u,
      0x7c0f9e16u, 0x8ee7eb4au, 0xfe1a7f9bu, 0x4fe342e2u,
  };
  static const uint32_t kPMinus1[8] = {
      0xfffffffeu, 0xffffffffu, 0xffffffffu, 0x00000000u,
      0x00000000u, 0x00000000u, 0x00000001u, 0xffffffffu,
  };
  static const uint32_t kExpGxGyModP[8] = {
      0xc45209acu, 0x31bac195u, 0x096cda3du, 0x7dfafdb3u,
      0x834c5e4au, 0x8bd273e2u, 0x6e2462a5u, 0xc6d07b44u,
  };
  static const uint32_t kExpPMinus1SqModP[8] = {
      0x00000000u, 0x00000003u, 0xfffffffeu, 0x00000001u,
      0x00000002u, 0xfffffffdu, 0x00000003u, 0xfffffffeu,
  };
  static const uint32_t kExpGxGyModN[8] = {
      0xf2508da1u, 0x9bb7aaddu, 0xc265eeb4u, 0xec817f5fu,
      0x001471ddu, 0xf9df5ea0u, 0x30806259u, 0x2c0541c9u,
  };

  bool ok = true;
  ok &= run_mul256_case(uart, mont, "Gx * Gy * R^-1 mod p", kGx, kGy, kP256P, kExpGxGyModP);
  ok &= run_mul256_case(uart, mont, "(p-1)^2 * R^-1 mod p", kPMinus1, kPMinus1, kP256P,
                        kExpPMinus1SqModP);
  ok &= run_mul256_case(uart, mont, "Gx * Gy * R^-1 mod n", kGx, kGy, kP256N, kExpGxGyModN);
  return ok;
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

  const bool expected_valid = !corrupt_digest;
  if (valid == expected_valid) {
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

static bool run_modexp_128_test(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont) {
  static const uint32_t kM[] = {0x29462882u, 0x12caa2d5u, 0xb80e1c66u, 0x1006807fu};
  static const uint32_t kE[] = {0x3285c343u, 0x2acbcb0fu, 0x4d023228u, 0x2ecc73dbu};
  static const uint32_t kN[] = {0xd40c4727u, 0x2441b25fu, 0x13792821u, 0xc074a5d3u};
  static const uint32_t kC[] = {0xaf3756cfu, 0xaab8577du, 0x0a86ff14u, 0xd8c16995u};
  static const ModExpVector kVec = {"128-bit modexp", kM, kE, 4, kN, kC, 4};
  return run_modexp_vector(uart, mont, &kVec);
}

static bool run_all_tests(const UART_HandleTypeDef *uart, const MONT_HandleTypeDef *mont) {
  static const uint32_t kM1[] = {0x00000003u};
  static const uint32_t kE1[] = {0x00000007u};
  static const uint32_t kN1[] = {0x0000000bu};
  static const uint32_t kC1[] = {0x00000009u};

  static const uint32_t kM2[] = {0x00000001u, 0x946473e1u};
  static const uint32_t kE2[] = {0x00000001u, 0x0e85e74fu};
  static const uint32_t kN2[] = {0x00000001u, 0x70754797u};
  static const uint32_t kC2[] = {0x00000000u, 0x7761ed4fu};

  static const uint32_t kM3[] = {0xb6684dc3u, 0x79a5824bu};
  static const uint32_t kE3[] = {0x00010001u};
  static const uint32_t kN3[] = {0xf077656fu, 0x3bf9e69bu};
  static const uint32_t kC3[] = {0x132d8e17u, 0xdd4d85a4u};

  static const ModExpVector kModExpVectors[] = {
      {"32-bit modexp", kM1, kE1, 1, kN1, kC1, 1},
      {"64-bit modexp", kM2, kE2, 2, kN2, kC2, 2},
      {"64-bit modexp (e=65537)", kM3, kE3, 1, kN3, kC3, 2},
  };

  uint32_t name0 = 0, name1 = 0, version = 0;
  if (HAL_MONT_GetInfo(mont, &name0, &name1, &version) != HAL_OK ||
      name0 != 0x6d6f6465u || name1 != 0x78702020u) {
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
  all_ok &= run_mul256_tests(uart, mont);
  all_ok &= run_ecdsa_offcurve_case(uart, mont);
  all_ok &= run_ecdsa_p256_case(uart, mont, false);

  write_text(uart, all_ok ? "MONTGOMERY PASS\r\n" : "MONTGOMERY FAIL\r\n");
  return all_ok;
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = CCCD_UART0_BASE,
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
      run_modexp_128_test(&uart, &mont);
      write_text(&uart, "mont> ");
    }
  }
  return 1;
}
