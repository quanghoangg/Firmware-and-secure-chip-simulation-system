#ifndef HONHON_HAL_EDN_H_
#define HONHON_HAL_EDN_H_

#include <stdint.h>

#include "honhon_hal_def.h"

typedef struct {
  uintptr_t Instance;
  uint32_t GenerateBlocks;
  uint32_t RequestsBetweenReseeds;
} EDN_HandleTypeDef;

// Start auto-request mode on a disabled EDN after entropy_src and CSRNG are enabled.
// Each GenerateBlocks unit is 128 bits. The reseed interval counts Generate commands.
HAL_StatusTypeDef HAL_EDN_Init(const EDN_HandleTypeDef *edn);

#endif
