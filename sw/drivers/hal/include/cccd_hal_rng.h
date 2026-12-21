#ifndef CCCD_HAL_RNG_H_
#define CCCD_HAL_RNG_H_

#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  uintptr_t EntropySrcInstance;
  uintptr_t CsrngInstance;
} RNG_HandleTypeDef;

/* Initialize hardware entropy source and DRBG for byte generation. */
HAL_StatusTypeDef HAL_RNG_Init(const RNG_HandleTypeDef *hrng);

/* Fill out[0..len-1] with random bytes from the initialized RNG. */
HAL_StatusTypeDef HAL_RNG_GenerateBytes(const RNG_HandleTypeDef *hrng,
                                        uint8_t *out, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* CCCD_HAL_RNG_H_ */
