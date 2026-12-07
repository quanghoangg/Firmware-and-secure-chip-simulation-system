#ifndef CCCD_HAL_OTBN_H_
#define CCCD_HAL_OTBN_H_

#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"

typedef struct {
  uintptr_t Instance;
} OTBN_HandleTypeDef;

// Enable the entropy source, CSRNG and EDN before using OTBN.
// Supply an OTBN-linked program starting at IMEM offset zero and its initial
// data (including any space that must start at zero) at DMEM offset zero.
HAL_StatusTypeDef HAL_OTBN_Load(const OTBN_HandleTypeDef *otbn, const uint32_t *imem,
                                size_t imem_words, const uint32_t *dmem, size_t dmem_words);

// DMEM addresses are byte offsets aligned to a 32-bit word.
HAL_StatusTypeDef HAL_OTBN_WriteData(const OTBN_HandleTypeDef *otbn, size_t offset,
                                     const uint32_t *words, size_t word_count);
HAL_StatusTypeDef HAL_OTBN_ReadData(const OTBN_HandleTypeDef *otbn, size_t offset,
                                    uint32_t *words, size_t word_count);

// Starts execution and waits for completion. Reset after a timeout.
HAL_StatusTypeDef HAL_OTBN_Execute(const OTBN_HandleTypeDef *otbn);

#endif
