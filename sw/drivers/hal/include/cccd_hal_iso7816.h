#ifndef CCCD_HAL_ISO7816_H_
#define CCCD_HAL_ISO7816_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"

typedef struct {
  uintptr_t Instance;
} ISO7816_HandleTypeDef;

// A session becomes ready after the hardware has sent its ATR.
bool HAL_ISO7816_IsReady(const ISO7816_HandleTypeDef *card);
bool HAL_ISO7816_HasRxByte(const ISO7816_HandleTypeDef *hcard);
HAL_StatusTypeDef HAL_ISO7816_Receive(const ISO7816_HandleTypeDef *card,
                                      uint8_t *data, size_t length);
HAL_StatusTypeDef HAL_ISO7816_Transmit(const ISO7816_HandleTypeDef *card,
                                       const uint8_t *data, size_t length);

#endif
