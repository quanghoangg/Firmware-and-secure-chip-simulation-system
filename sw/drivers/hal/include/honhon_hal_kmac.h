#ifndef HONHON_HAL_KMAC_H_
#define HONHON_HAL_KMAC_H_

#include <stddef.h>
#include <stdint.h>

#include "honhon_hal_def.h"

enum { HAL_KMAC_MAX_CUSTOM_BYTES = 32 };

typedef enum {
  HAL_KMAC_SHA3_224,
  HAL_KMAC_SHA3_256,
  HAL_KMAC_SHA3_384,
  HAL_KMAC_SHA3_512,
  HAL_KMAC_SHAKE128,
  HAL_KMAC_SHAKE256,
  HAL_KMAC_128,
  HAL_KMAC_256,
} KMAC_AlgorithmTypeDef;

typedef struct {
  uintptr_t Instance;
} KMAC_HandleTypeDef;

// Select EDN entropy mode. Start EDN before initializing KMAC.
HAL_StatusTypeDef HAL_KMAC_Init(const KMAC_HandleTypeDef *kmac);

// SHA3 modes require the matching digest size. SHAKE accepts variable output length.
HAL_StatusTypeDef HAL_KMAC_Hash(const KMAC_HandleTypeDef *kmac,
                                KMAC_AlgorithmTypeDef algorithm,
                                const uint8_t *message, size_t length,
                                uint8_t *digest, size_t digest_length);

// KeyLength is 16, 24, 32, 48 or 64 bytes. A NULL KeyShare1 means an all-zero share.
// Message and Custom can be NULL when their lengths are zero.
HAL_StatusTypeDef HAL_KMAC_Compute(
    const KMAC_HandleTypeDef *kmac, KMAC_AlgorithmTypeDef algorithm,
    const uint8_t *key_share0, const uint8_t *key_share1, size_t key_length,
    const uint8_t *custom, size_t custom_length,
    const uint8_t *message, size_t length, uint8_t *digest, size_t digest_length);

#endif
