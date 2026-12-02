#ifndef HONHON_HAL_HMAC_H_
#define HONHON_HAL_HMAC_H_

#include <stddef.h>
#include <stdint.h>

#include "honhon_hal_def.h"

typedef struct {
  uintptr_t Instance;
} HMAC_HandleTypeDef;

typedef enum {
  HAL_HMAC_SHA256 = 32,
  HAL_HMAC_SHA384 = 48,
  HAL_HMAC_SHA512 = 64,
} HMAC_AlgorithmTypeDef;

// Digest buffers must hold Algorithm bytes, in the standard digest byte order.
// Message may be NULL when Length is zero.
HAL_StatusTypeDef HAL_HMAC_Hash(const HMAC_HandleTypeDef *hmac,
                                HMAC_AlgorithmTypeDef algorithm,
                                const uint8_t *message, size_t length, uint8_t *digest);
HAL_StatusTypeDef HAL_HMAC_Compute(const HMAC_HandleTypeDef *hmac,
                                   HMAC_AlgorithmTypeDef algorithm,
                                   const uint8_t *key, size_t key_length,
                                   const uint8_t *message, size_t length, uint8_t *digest);

#endif
