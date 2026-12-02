#ifndef HONHON_HAL_INTERNAL_H_
#define HONHON_HAL_INTERNAL_H_

#include "honhon_hal_def.h"
#include "sw/device/lib/base/mmio.h"

enum { kHalPollLimit = 200000 };

static inline HAL_StatusTypeDef hal_wait_bits(mmio_region_t region, ptrdiff_t offset,
                                               uint32_t mask, uint32_t value,
                                               uint32_t error_mask) {
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = mmio_region_read32(region, offset);
    if ((status & error_mask) != 0) {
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
