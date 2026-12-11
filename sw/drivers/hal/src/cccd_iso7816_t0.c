#include "cccd_iso7816_t0.h"

_Static_assert(sizeof(ISO7816_T0_Header) == 5, "T=0 header must be five bytes");

HAL_StatusTypeDef ISO7816_T0_ReadHeader(const ISO7816_HandleTypeDef *card,
                                        ISO7816_T0_Header *header) {
  return HAL_ISO7816_Receive(card, (uint8_t *)header, sizeof(*header));
}

HAL_StatusTypeDef ISO7816_T0_ReadBody(const ISO7816_HandleTypeDef *card,
                                      uint8_t ins, uint8_t *data, size_t length) {
  // An ACK equal to INS requests all the remaining data bytes.
  if (HAL_ISO7816_Transmit(card, &ins, 1) != HAL_OK) {
    return HAL_ERROR;
  }
  return HAL_ISO7816_Receive(card, data, length);
}

HAL_StatusTypeDef ISO7816_T0_Reply(const ISO7816_HandleTypeDef *card, uint8_t ins,
                                   const uint8_t *data, size_t length, uint16_t status) {
  if (length != 0 && (HAL_ISO7816_Transmit(card, &ins, 1) != HAL_OK ||
                      HAL_ISO7816_Transmit(card, data, length) != HAL_OK)) {
    return HAL_ERROR;
  }
  const uint8_t status_bytes[] = {(uint8_t)(status >> 8), (uint8_t)status};
  return HAL_ISO7816_Transmit(card, status_bytes, sizeof(status_bytes));
}
