#ifndef HONHON_HAL_AES_H_
#define HONHON_HAL_AES_H_

#include <stddef.h>
#include <stdint.h>

#include "honhon_hal_def.h"

enum { HAL_AES_BLOCK_BYTES = 16 };

typedef enum {
  HAL_AES_ECB,
  HAL_AES_CBC,
  HAL_AES_CFB,
  HAL_AES_OFB,
  HAL_AES_CTR,
} AES_ModeTypeDef;

typedef enum {
  HAL_AES_ENCRYPT,
  HAL_AES_DECRYPT,
} AES_OperationTypeDef;

typedef struct {
  uintptr_t Instance;
  AES_ModeTypeDef Mode;
  AES_OperationTypeDef Operation;
} AES_HandleTypeDef;

// Initialize after EDN is available. The two key shares are XORed in hardware.
// KeyLength is 16, 24 or 32 bytes. A NULL KeyShare1 means an all-zero share.
// Supply a full initial IV for CBC, CFB, OFB or CTR. ECB can use a NULL IV.
HAL_StatusTypeDef HAL_AES_Init(const AES_HandleTypeDef *aes,
                               const uint8_t *key_share0, const uint8_t *key_share1,
                               size_t key_length, const uint8_t iv[HAL_AES_BLOCK_BYTES]);

// Process one complete block. Input and output may refer to the same buffer.
HAL_StatusTypeDef HAL_AES_ProcessBlock(const AES_HandleTypeDef *aes,
                                       const uint8_t input[HAL_AES_BLOCK_BYTES],
                                       uint8_t output[HAL_AES_BLOCK_BYTES]);
HAL_StatusTypeDef HAL_AES_Reseed(const AES_HandleTypeDef *aes);
HAL_StatusTypeDef HAL_AES_Clear(const AES_HandleTypeDef *aes);

#endif
