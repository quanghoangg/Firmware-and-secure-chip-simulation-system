#ifndef HONHON_HAL_ENTROPY_SRC_H_
#define HONHON_HAL_ENTROPY_SRC_H_

#include <stdbool.h>
#include <stdint.h>

#include "honhon_hal_def.h"

enum { HAL_ENTROPY_SRC_SEED_WORDS = 12 };

typedef struct {
  uintptr_t Instance;
  bool RouteToSoftware;
} ENTROPY_SRC_HandleTypeDef;

// Use the hardware conditioner and reset health-test thresholds.
// Select either the CSRNG hardware interface or the firmware readout path.
HAL_StatusTypeDef HAL_ENTROPY_SRC_Init(const ENTROPY_SRC_HandleTypeDef *entropy);

// Read one conditioned 384-bit seed in register order in software routing mode.
HAL_StatusTypeDef HAL_ENTROPY_SRC_ReadSeed(
    const ENTROPY_SRC_HandleTypeDef *entropy, uint32_t seed[HAL_ENTROPY_SRC_SEED_WORDS]);

#endif
