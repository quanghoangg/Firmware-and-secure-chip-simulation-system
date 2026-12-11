#ifndef CCCD_ISO7816_T0_H_
#define CCCD_ISO7816_T0_H_

#include "cccd_hal_iso7816.h"

typedef struct {
  uint8_t cla;
  uint8_t ins;
  uint8_t p1;
  uint8_t p2;
  uint8_t p3;
} ISO7816_T0_Header;

HAL_StatusTypeDef ISO7816_T0_ReadHeader(const ISO7816_HandleTypeDef *card,
                                        ISO7816_T0_Header *header);
HAL_StatusTypeDef ISO7816_T0_ReadBody(const ISO7816_HandleTypeDef *card,
                                      uint8_t ins, uint8_t *data, size_t length);
HAL_StatusTypeDef ISO7816_T0_Reply(const ISO7816_HandleTypeDef *card, uint8_t ins,
                                   const uint8_t *data, size_t length, uint16_t status);

#endif
