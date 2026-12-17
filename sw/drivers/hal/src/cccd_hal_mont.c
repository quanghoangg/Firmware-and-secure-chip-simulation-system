#include "cccd_hal_mont.h"

#include "cccd.h"

enum {
  kMontPollLimit = 50000000u,
  kMulPollLimit = 10000u,
};

_Static_assert(HAL_MONT_MUL256_WORDS == MONT_MUL256_WORDS,
               "HAL_MONT_MUL256_WORDS must match MONT_MUL256_WORDS");

static HAL_StatusTypeDef wait_status_ready(volatile const uint32_t *status_reg,
                                           uint32_t ready_mask, uint32_t limit) {
  for (uint32_t i = 0; i < limit; ++i) {
    if ((*status_reg & ready_mask) != 0u) {
      return HAL_OK;
    }
  }
  return HAL_TIMEOUT;
}

static uint32_t compute_n0_prime(uint32_t n0) {
  // Newton-Raphson inversion mod 2^32 for odd n0: inv * n0 == 1 (mod 2^32).
  uint32_t inv = 1u;
  for (unsigned i = 0; i < 5u; ++i) {
    inv *= 2u - n0 * inv;
  }
  return 0u - inv;
}

HAL_StatusTypeDef HAL_MONT_GetInfo(const MONT_HandleTypeDef *mont,
                                   uint32_t *name0, uint32_t *name1,
                                   uint32_t *version) {
  if (mont == NULL || mont->Instance == 0) {
    return HAL_ERROR;
  }
  const MONT_TypeDef *const regs = (const MONT_TypeDef *)mont->Instance;
  if (name0 != NULL) {
    *name0 = regs->NAME0;
  }
  if (name1 != NULL) {
    *name1 = regs->NAME1;
  }
  if (version != NULL) {
    *version = regs->VERSION;
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_MONT_ModExp(const MONT_HandleTypeDef *mont,
                                  const uint32_t *base,
                                  const uint32_t *exponent, size_t exponent_words,
                                  const uint32_t *modulus, size_t modulus_words,
                                  uint32_t *result, uint64_t *cycles_out) {
  if (mont == NULL || mont->Instance == 0 ||
      base == NULL || exponent == NULL || modulus == NULL || result == NULL ||
      modulus_words == 0 || modulus_words > HAL_MONT_MAX_WORDS ||
      exponent_words == 0 || exponent_words > modulus_words) {
    return HAL_ERROR;
  }
  // Montgomery reduction requires an odd modulus.
  if ((modulus[modulus_words - 1] & 1u) == 0u) {
    return HAL_ERROR;
  }

  // secworks/modexp's residue and montprod datapaths require at least two
  // leading zero bits of headroom above the modulus to prevent intermediate
  // overflow (s + A + M < 4*M < 2^(32*hw_words)). Prepend one zero word when
  // either of the top two bits of modulus[0] is set.
  const size_t pad = (modulus[0] & 0xc0000000u) != 0u ? 1u : 0u;
  const size_t hw_words = modulus_words + pad;
  if (hw_words > HAL_MONT_MAX_WORDS) {
    return HAL_ERROR;
  }

  MONT_TypeDef *const regs = (MONT_TypeDef *)mont->Instance;
  const uint32_t ready = CCCD_BIT(MONT_STATUS_READY_BIT);
  HAL_StatusTypeDef status = wait_status_ready(&regs->STATUS, ready, kMontPollLimit);
  if (status != HAL_OK) {
    return status;
  }

  regs->MESSAGE_PTR_RST = 0u;
  for (size_t i = 0; i < pad; ++i) {
    regs->MESSAGE_DATA = 0u;
  }
  for (size_t i = 0; i < modulus_words; ++i) {
    regs->MESSAGE_DATA = base[i];
  }

  // modexp_core iterates over modulus_length words of exponent memory, so
  // prepend zero words to align exponent with hw_words.
  regs->EXPONENT_PTR_RST = 0u;
  for (size_t i = 0; i < hw_words - exponent_words; ++i) {
    regs->EXPONENT_DATA = 0u;
  }
  for (size_t i = 0; i < exponent_words; ++i) {
    regs->EXPONENT_DATA = exponent[i];
  }
  regs->EXPONENT_LENGTH = (uint32_t)hw_words;

  regs->MODULUS_PTR_RST = 0u;
  for (size_t i = 0; i < pad; ++i) {
    regs->MODULUS_DATA = 0u;
  }
  for (size_t i = 0; i < modulus_words; ++i) {
    regs->MODULUS_DATA = modulus[i];
  }
  regs->MODULUS_LENGTH = (uint32_t)hw_words;

  regs->CTRL = CCCD_BIT(MONT_CTRL_START_BIT);

  status = wait_status_ready(&regs->STATUS, ready, kMontPollLimit);
  if (status != HAL_OK) {
    return status;
  }

  if (cycles_out != NULL) {
    const uint32_t hi = regs->CYCLES_HIGH;
    const uint32_t lo = regs->CYCLES_LOW;
    *cycles_out = ((uint64_t)hi << 32) | (uint64_t)lo;
  }

  regs->RESULT_PTR_RST = 0u;
  for (size_t i = 0; i < pad; ++i) {
    (void)regs->RESULT_DATA;
  }
  for (size_t i = 0; i < modulus_words; ++i) {
    result[i] = regs->RESULT_DATA;
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_MONT_Mul256SetModulus(const MONT_HandleTypeDef *mont,
                                            const uint32_t modulus[HAL_MONT_MUL256_WORDS]) {
  if (mont == NULL || mont->Instance == 0 || modulus == NULL) {
    return HAL_ERROR;
  }
  if ((modulus[0] & 1u) == 0u) {
    return HAL_ERROR;
  }

  MONT_TypeDef *const regs = (MONT_TypeDef *)mont->Instance;
  HAL_StatusTypeDef status =
      wait_status_ready(&regs->MUL_STATUS, CCCD_BIT(MONT_MUL_STATUS_READY_BIT), kMulPollLimit);
  if (status != HAL_OK) {
    return status;
  }

  regs->MUL_N0_PRIME = compute_n0_prime(modulus[0]);
  for (size_t i = 0; i < HAL_MONT_MUL256_WORDS; ++i) {
    regs->MUL_N[i] = modulus[i];
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_MONT_Mul256Exec(const MONT_HandleTypeDef *mont,
                                      const uint32_t a[HAL_MONT_MUL256_WORDS],
                                      const uint32_t b[HAL_MONT_MUL256_WORDS],
                                      uint32_t result[HAL_MONT_MUL256_WORDS],
                                      uint32_t *cycles_out) {
  if (mont == NULL || mont->Instance == 0 || a == NULL || b == NULL || result == NULL) {
    return HAL_ERROR;
  }

  MONT_TypeDef *const regs = (MONT_TypeDef *)mont->Instance;
  const uint32_t ready = CCCD_BIT(MONT_MUL_STATUS_READY_BIT);
  if ((regs->MUL_STATUS & ready) == 0u) {
    HAL_StatusTypeDef status = wait_status_ready(&regs->MUL_STATUS, ready, kMulPollLimit);
    if (status != HAL_OK) {
      return status;
    }
  }

  regs->MUL_A[0] = a[0]; regs->MUL_B[0] = b[0];
  regs->MUL_A[1] = a[1]; regs->MUL_B[1] = b[1];
  regs->MUL_A[2] = a[2]; regs->MUL_B[2] = b[2];
  regs->MUL_A[3] = a[3]; regs->MUL_B[3] = b[3];
  regs->MUL_A[4] = a[4]; regs->MUL_B[4] = b[4];
  regs->MUL_A[5] = a[5]; regs->MUL_B[5] = b[5];
  regs->MUL_A[6] = a[6]; regs->MUL_B[6] = b[6];
  regs->MUL_A[7] = a[7]; regs->MUL_B[7] = b[7];
  regs->MUL_CTRL = CCCD_BIT(MONT_MUL_CTRL_START_BIT);

  uint32_t poll = 0;
  while ((regs->MUL_STATUS & ready) == 0u) {
    if (++poll >= kMulPollLimit) {
      return HAL_TIMEOUT;
    }
  }

  if (cycles_out != NULL) {
    *cycles_out = regs->MUL_CYCLES;
  }
  result[0] = regs->MUL_RES[0];
  result[1] = regs->MUL_RES[1];
  result[2] = regs->MUL_RES[2];
  result[3] = regs->MUL_RES[3];
  result[4] = regs->MUL_RES[4];
  result[5] = regs->MUL_RES[5];
  result[6] = regs->MUL_RES[6];
  result[7] = regs->MUL_RES[7];
  return HAL_OK;
}

HAL_StatusTypeDef HAL_MONT_Mul256(const MONT_HandleTypeDef *mont,
                                  const uint32_t a[HAL_MONT_MUL256_WORDS],
                                  const uint32_t b[HAL_MONT_MUL256_WORDS],
                                  const uint32_t modulus[HAL_MONT_MUL256_WORDS],
                                  uint32_t result[HAL_MONT_MUL256_WORDS],
                                  uint32_t *cycles_out) {
  HAL_StatusTypeDef status = HAL_MONT_Mul256SetModulus(mont, modulus);
  if (status != HAL_OK) {
    return status;
  }
  return HAL_MONT_Mul256Exec(mont, a, b, result, cycles_out);
}
