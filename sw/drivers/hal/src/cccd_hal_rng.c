#include "cccd_hal_rng.h"

#include "cccd_hal_csrng.h"
#include "cccd_hal_entropy_src.h"

static void scrub_words(uint32_t *words, size_t count) {
  volatile uint32_t *const dst = words;
  for (size_t i = 0u; i < count; ++i) {
    dst[i] = 0u;
  }
}

static void scrub_bytes(uint8_t *bytes, size_t count) {
  volatile uint8_t *const dst = bytes;
  for (size_t i = 0u; i < count; ++i) {
    dst[i] = 0u;
  }
}

HAL_StatusTypeDef HAL_RNG_Init(const RNG_HandleTypeDef *hrng) {
  if (hrng == NULL || hrng->EntropySrcInstance == 0u ||
      hrng->CsrngInstance == 0u) {
    return HAL_ERROR;
  }

  const ENTROPY_SRC_HandleTypeDef entropy = {
      .Instance = hrng->EntropySrcInstance,
      .RouteToSoftware = false,
  };
  const CSRNG_HandleTypeDef csrng = {
      .Instance = hrng->CsrngInstance,
      .EnableSoftwareApp = true,
  };

  HAL_StatusTypeDef status = HAL_ENTROPY_SRC_Init(&entropy);
  if (status != HAL_OK) {
    return status;
  }
  status = HAL_CSRNG_Init(&csrng);
  if (status != HAL_OK) {
    return status;
  }
  return HAL_CSRNG_Instantiate(&csrng);
}

HAL_StatusTypeDef HAL_RNG_GenerateBytes(const RNG_HandleTypeDef *hrng,
                                        uint8_t *out, size_t len) {
  if (hrng == NULL || hrng->EntropySrcInstance == 0u ||
      hrng->CsrngInstance == 0u) {
    return HAL_ERROR;
  }
  if (len == 0u) {
    return HAL_OK;
  }
  if (out == NULL) {
    return HAL_ERROR;
  }

  const CSRNG_HandleTypeDef csrng = {
      .Instance = hrng->CsrngInstance,
      .EnableSoftwareApp = true,
  };

  uint32_t block[HAL_CSRNG_BLOCK_WORDS];
  const size_t block_bytes = HAL_CSRNG_BLOCK_WORDS * sizeof(uint32_t);
  size_t offset = 0u;
  HAL_StatusTypeDef status = HAL_OK;

  while (offset < len) {
    status = HAL_CSRNG_Generate(&csrng, block, HAL_CSRNG_BLOCK_WORDS);
    if (status != HAL_OK) {
      break;
    }

    const size_t remaining = len - offset;
    const size_t chunk = (remaining < block_bytes) ? remaining : block_bytes;
    for (size_t i = 0u; i < chunk; ++i) {
      const uint32_t word = block[i / 4u];
      out[offset + i] = (uint8_t)(word >> (8u * (i % 4u)));
    }
    offset += chunk;
  }

  scrub_words(block, HAL_CSRNG_BLOCK_WORDS);
  if (status != HAL_OK && offset > 0u) {
    scrub_bytes(out, offset);
  }
  return status;
}
