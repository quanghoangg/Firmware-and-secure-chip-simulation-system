#ifndef HONHON_HAL_CSRNG_H_
#define HONHON_HAL_CSRNG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "honhon_hal_def.h"

enum { HAL_CSRNG_BLOCK_WORDS = 4 };

typedef struct {
  uintptr_t Instance;
  bool EnableSoftwareApp;
} CSRNG_HandleTypeDef;

HAL_StatusTypeDef HAL_CSRNG_Init(const CSRNG_HandleTypeDef *csrng);

// These commands act on the software instance. Instantiate and reseed use entropy_src.
HAL_StatusTypeDef HAL_CSRNG_Instantiate(const CSRNG_HandleTypeDef *csrng);
HAL_StatusTypeDef HAL_CSRNG_Reseed(const CSRNG_HandleTypeDef *csrng);
// WordCount must be a positive multiple of four, up to 4095 blocks of four words.
HAL_StatusTypeDef HAL_CSRNG_Generate(const CSRNG_HandleTypeDef *csrng,
                                     uint32_t *words, size_t word_count);
HAL_StatusTypeDef HAL_CSRNG_Uninstantiate(const CSRNG_HandleTypeDef *csrng);

#endif
