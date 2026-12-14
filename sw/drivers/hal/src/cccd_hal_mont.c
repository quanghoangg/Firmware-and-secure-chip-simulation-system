#include "cccd_hal_mont.h"

#include "sw/device/lib/base/mmio.h"

enum {
  // secworks/modexp registers (0x000..0x1FF)
  kMontName0          = 0x000,
  kMontName1          = 0x004,
  kMontVersion        = 0x008,
  kMontCtrl           = 0x020,
  kMontStatus         = 0x024,
  kMontCyclesHigh     = 0x040,
  kMontCyclesLow      = 0x044,
  kMontModulusLength  = 0x080,
  kMontExponentLength = 0x084,
  kMontModulusPtrRst  = 0x0C0,
  kMontModulusData    = 0x0C4,
  kMontExponentPtrRst = 0x100,
  kMontExponentData   = 0x104,
  kMontMessagePtrRst  = 0x140,
  kMontMessageData    = 0x144,
  kMontResultPtrRst   = 0x180,
  kMontResultData     = 0x184,

  // 32-bit CIOS 256-bit Montgomery multiplier registers (0x200..0x29F)
  kMulCtrl            = 0x200,
  kMulStatus          = 0x204,
  kMulN0Prime         = 0x208,
  kMulCycles          = 0x20C,
  kMulABase           = 0x220,
  kMulBBase           = 0x240,
  kMulNBase           = 0x260,
  kMulResBase         = 0x280,

  kMontCtrlStartBit   = 1u << 0,
  kMontStatusReadyBit = 1u << 0,
  kMontPollLimit      = 50000000u,
  kMulPollLimit       = 10000u,
};

static HAL_StatusTypeDef wait_status_ready(mmio_region_t region, ptrdiff_t offset,
                                           uint32_t limit) {
  for (uint32_t i = 0; i < limit; ++i) {
    if ((mmio_region_read32(region, offset) & kMontStatusReadyBit) != 0) {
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
  const mmio_region_t region = mmio_region_from_addr(mont->Instance);
  if (name0 != NULL) {
    *name0 = mmio_region_read32(region, kMontName0);
  }
  if (name1 != NULL) {
    *name1 = mmio_region_read32(region, kMontName1);
  }
  if (version != NULL) {
    *version = mmio_region_read32(region, kMontVersion);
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
  if ((modulus[modulus_words - 1] & 1u) == 0) {
    return HAL_ERROR;
  }

  // secworks/modexp's residue and montprod datapaths require at least two
  // leading zero bits of headroom above the modulus to prevent intermediate
  // overflow (s + A + M < 4*M < 2^(32*hw_words)). Prepend one zero word when
  // either of the top two bits of modulus[0] is set.
  const size_t pad = (modulus[0] & 0xc0000000u) != 0 ? 1u : 0u;
  const size_t hw_words = modulus_words + pad;
  if (hw_words > HAL_MONT_MAX_WORDS) {
    return HAL_ERROR;
  }

  const mmio_region_t region = mmio_region_from_addr(mont->Instance);
  HAL_StatusTypeDef status = wait_status_ready(region, kMontStatus, kMontPollLimit);
  if (status != HAL_OK) {
    return status;
  }

  mmio_region_write32(region, kMontMessagePtrRst, 0);
  for (size_t i = 0; i < pad; ++i) {
    mmio_region_write32(region, kMontMessageData, 0);
  }
  for (size_t i = 0; i < modulus_words; ++i) {
    mmio_region_write32(region, kMontMessageData, base[i]);
  }

  // modexp_core iterates over modulus_length words of exponent memory, so
  // prepend zero words to align exponent with hw_words.
  mmio_region_write32(region, kMontExponentPtrRst, 0);
  for (size_t i = 0; i < hw_words - exponent_words; ++i) {
    mmio_region_write32(region, kMontExponentData, 0);
  }
  for (size_t i = 0; i < exponent_words; ++i) {
    mmio_region_write32(region, kMontExponentData, exponent[i]);
  }
  mmio_region_write32(region, kMontExponentLength, (uint32_t)hw_words);

  mmio_region_write32(region, kMontModulusPtrRst, 0);
  for (size_t i = 0; i < pad; ++i) {
    mmio_region_write32(region, kMontModulusData, 0);
  }
  for (size_t i = 0; i < modulus_words; ++i) {
    mmio_region_write32(region, kMontModulusData, modulus[i]);
  }
  mmio_region_write32(region, kMontModulusLength, (uint32_t)hw_words);

  mmio_region_write32(region, kMontCtrl, kMontCtrlStartBit);

  status = wait_status_ready(region, kMontStatus, kMontPollLimit);
  if (status != HAL_OK) {
    return status;
  }

  if (cycles_out != NULL) {
    const uint32_t hi = mmio_region_read32(region, kMontCyclesHigh);
    const uint32_t lo = mmio_region_read32(region, kMontCyclesLow);
    *cycles_out = ((uint64_t)hi << 32) | (uint64_t)lo;
  }

  mmio_region_write32(region, kMontResultPtrRst, 0);
  for (size_t i = 0; i < pad; ++i) {
    (void)mmio_region_read32(region, kMontResultData);
  }
  for (size_t i = 0; i < modulus_words; ++i) {
    result[i] = mmio_region_read32(region, kMontResultData);
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_MONT_Mul256SetModulus(const MONT_HandleTypeDef *mont,
                                            const uint32_t modulus[HAL_MONT_MUL256_WORDS]) {
  if (mont == NULL || mont->Instance == 0 || modulus == NULL) {
    return HAL_ERROR;
  }
  if ((modulus[0] & 1u) == 0) {
    return HAL_ERROR;
  }

  const mmio_region_t region = mmio_region_from_addr(mont->Instance);
  HAL_StatusTypeDef status = wait_status_ready(region, kMulStatus, kMulPollLimit);
  if (status != HAL_OK) {
    return status;
  }

  mmio_region_write32(region, kMulN0Prime, compute_n0_prime(modulus[0]));
  for (size_t i = 0; i < HAL_MONT_MUL256_WORDS; ++i) {
    mmio_region_write32(region, kMulNBase + (ptrdiff_t)(i * sizeof(uint32_t)), modulus[i]);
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

  volatile uint32_t *const status_reg = (volatile uint32_t *)(mont->Instance + kMulStatus);
  volatile uint32_t *const ctrl_reg   = (volatile uint32_t *)(mont->Instance + kMulCtrl);
  volatile uint32_t *const reg_a      = (volatile uint32_t *)(mont->Instance + kMulABase);
  volatile uint32_t *const reg_b      = (volatile uint32_t *)(mont->Instance + kMulBBase);
  volatile uint32_t *const reg_res    = (volatile uint32_t *)(mont->Instance + kMulResBase);

  if ((*status_reg & kMontStatusReadyBit) == 0) {
    HAL_StatusTypeDef status =
        wait_status_ready(mmio_region_from_addr(mont->Instance), kMulStatus, kMulPollLimit);
    if (status != HAL_OK) {
      return status;
    }
  }

  reg_a[0] = a[0]; reg_b[0] = b[0];
  reg_a[1] = a[1]; reg_b[1] = b[1];
  reg_a[2] = a[2]; reg_b[2] = b[2];
  reg_a[3] = a[3]; reg_b[3] = b[3];
  reg_a[4] = a[4]; reg_b[4] = b[4];
  reg_a[5] = a[5]; reg_b[5] = b[5];
  reg_a[6] = a[6]; reg_b[6] = b[6];
  reg_a[7] = a[7]; reg_b[7] = b[7];
  *ctrl_reg = kMontCtrlStartBit;

  uint32_t poll = 0;
  while ((*status_reg & kMontStatusReadyBit) == 0) {
    if (++poll >= kMulPollLimit) {
      return HAL_TIMEOUT;
    }
  }

  if (cycles_out != NULL) {
    *cycles_out = *(volatile uint32_t *)(mont->Instance + kMulCycles);
  }
  result[0] = reg_res[0];
  result[1] = reg_res[1];
  result[2] = reg_res[2];
  result[3] = reg_res[3];
  result[4] = reg_res[4];
  result[5] = reg_res[5];
  result[6] = reg_res[6];
  result[7] = reg_res[7];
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
