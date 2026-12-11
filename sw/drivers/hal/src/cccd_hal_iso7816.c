#include "cccd_hal_iso7816.h"

enum {
  kStatus = 0x00,
  kRxData = 0x04,
  kTxData = 0x08,
  kSessionActive = 1u << 0,
  kAtrDone = 1u << 1,
  kRxReady = 1u << 2,
  kTxReady = 1u << 3,
  kRxOverrun = 1u << 4,
  kRxError = 1u << 8,
};
static const uint32_t kRxValid = UINT32_C(1) << 31;

static volatile uint32_t *reg(const ISO7816_HandleTypeDef *card, unsigned offset) {
  return (volatile uint32_t *)(card->Instance + offset);
}

bool HAL_ISO7816_IsReady(const ISO7816_HandleTypeDef *card) {
  const uint32_t ready = kSessionActive | kAtrDone;
  return (*reg(card, kStatus) & ready) == ready;
}

static HAL_StatusTypeDef wait_ready(const ISO7816_HandleTypeDef *card, uint32_t ready) {
  for (;;) {
    uint32_t status = *reg(card, kStatus);
    if ((status & (kSessionActive | kRxOverrun)) != kSessionActive) {
      return HAL_ERROR;
    }
    if (status & ready) {
      return HAL_OK;
    }
  }
}

HAL_StatusTypeDef HAL_ISO7816_Receive(const ISO7816_HandleTypeDef *card,
                                      uint8_t *data, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    if (wait_ready(card, kRxReady) != HAL_OK) {
      return HAL_ERROR;
    }
    uint32_t word = *reg(card, kRxData);
    if ((word & (kRxValid | kRxError)) != kRxValid) {
      return HAL_ERROR;
    }
    data[i] = (uint8_t)word;
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ISO7816_Transmit(const ISO7816_HandleTypeDef *card,
                                       const uint8_t *data, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    if (wait_ready(card, kTxReady) != HAL_OK) {
      return HAL_ERROR;
    }
    *reg(card, kTxData) = data[i];
  }
  return HAL_OK;
}
