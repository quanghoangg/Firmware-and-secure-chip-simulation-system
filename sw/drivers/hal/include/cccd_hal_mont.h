#ifndef CCCD_HAL_MONT_H_
#define CCCD_HAL_MONT_H_

#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"

enum {
  HAL_MONT_MAX_WORDS = 255,
  HAL_MONT_MUL256_WORDS = 8,
};

typedef struct {
  uintptr_t Instance;
} MONT_HandleTypeDef;

HAL_StatusTypeDef HAL_MONT_GetInfo(const MONT_HandleTypeDef *mont,
                                   uint32_t *name0, uint32_t *name1,
                                   uint32_t *version);

// Computes result = base^exponent mod modulus using the secworks/modexp core.
// Operands are 32-bit words in big-endian word order (index 0 is most
// significant). modulus must be odd with 1 <= modulus_words <= HAL_MONT_MAX_WORDS
// and 1 <= exponent_words <= modulus_words. Shorter exponents are automatically
// left-padded with zero words to modulus_words.
HAL_StatusTypeDef HAL_MONT_ModExp(const MONT_HandleTypeDef *mont,
                                  const uint32_t *base,
                                  const uint32_t *exponent, size_t exponent_words,
                                  const uint32_t *modulus, size_t modulus_words,
                                  uint32_t *result, uint64_t *cycles_out);

// Configures the odd 256-bit modulus (little-endian words, index 0 = LSW) and
// its Montgomery constant n0' = -modulus[0]^(-1) mod 2^32 for the 32-bit CIOS
// multiplier. Call once before a batch of HAL_MONT_Mul256Exec() operations.
HAL_StatusTypeDef HAL_MONT_Mul256SetModulus(const MONT_HandleTypeDef *mont,
                                            const uint32_t modulus[HAL_MONT_MUL256_WORDS]);

// Computes result = a * b * 2^(-256) mod modulus using the modulus previously
// loaded by HAL_MONT_Mul256SetModulus(). All 256-bit operands use little-endian
// 32-bit word order (index 0 = LSW).
HAL_StatusTypeDef HAL_MONT_Mul256Exec(const MONT_HandleTypeDef *mont,
                                      const uint32_t a[HAL_MONT_MUL256_WORDS],
                                      const uint32_t b[HAL_MONT_MUL256_WORDS],
                                      uint32_t result[HAL_MONT_MUL256_WORDS],
                                      uint32_t *cycles_out);

// Convenience one-shot 256-bit Montgomery multiplication: sets modulus and
// computes result = a * b * 2^(-256) mod modulus (little-endian words).
HAL_StatusTypeDef HAL_MONT_Mul256(const MONT_HandleTypeDef *mont,
                                  const uint32_t a[HAL_MONT_MUL256_WORDS],
                                  const uint32_t b[HAL_MONT_MUL256_WORDS],
                                  const uint32_t modulus[HAL_MONT_MUL256_WORDS],
                                  uint32_t result[HAL_MONT_MUL256_WORDS],
                                  uint32_t *cycles_out);

#endif
