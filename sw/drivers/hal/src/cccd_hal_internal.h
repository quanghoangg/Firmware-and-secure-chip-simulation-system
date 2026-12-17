#ifndef CCCD_HAL_INTERNAL_H_
#define CCCD_HAL_INTERNAL_H_

#include "cccd.h"
#include "cccd_hal_def.h"

enum { kHalPollLimit = 200000 };

static inline HAL_StatusTypeDef hal_wait_bits(volatile const uint32_t *reg,
                                              uint32_t mask, uint32_t value,
                                              uint32_t error_mask) {
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = *reg;
    if ((status & error_mask) != 0u) {
      return HAL_ERROR;
    }
    if ((status & mask) == value) {
      return HAL_OK;
    }
  }
  return HAL_TIMEOUT;
}

static inline uint32_t hal_load_le32(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static inline void hal_store_le32(uint8_t *bytes, uint32_t word) {
  for (size_t i = 0; i < sizeof(word); ++i) {
    bytes[i] = (uint8_t)(word >> (8 * i));
  }
}

#endif
