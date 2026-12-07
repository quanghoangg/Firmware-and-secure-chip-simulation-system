#ifndef CCCD_HAL_FLASH_H_
#define CCCD_HAL_FLASH_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"

typedef struct {
  uintptr_t Instance;
} FLASH_HandleTypeDef;

// Initialize the controller before configuring regions or transferring data.
HAL_StatusTypeDef HAL_FLASH_Init(const FLASH_HandleTypeDef *flash);

// Configure a plaintext data region. The address is page-aligned and absolute.
// Lower region indices take precedence over higher indices when ranges overlap.
HAL_StatusTypeDef HAL_FLASH_ConfigureDataRegion(const FLASH_HandleTypeDef *flash,
                                               unsigned region_index, uintptr_t address,
                                               size_t page_count, bool writable);

// Use absolute flash addresses, aligned to a page for erase and to a 32-bit
// word for read/program. Erase the target page before programming new data.
// Serialize calls. Keep code and buffers outside the bank being updated.
// After an operation times out, reset the controller before issuing commands.
HAL_StatusTypeDef HAL_FLASH_ErasePage(const FLASH_HandleTypeDef *flash, uintptr_t address);
HAL_StatusTypeDef HAL_FLASH_Program(const FLASH_HandleTypeDef *flash, uintptr_t address,
                                    const uint32_t *words, size_t word_count);
HAL_StatusTypeDef HAL_FLASH_Read(const FLASH_HandleTypeDef *flash, uintptr_t address,
                                 uint32_t *words, size_t word_count);

#endif
