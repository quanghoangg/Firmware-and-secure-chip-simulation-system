#include "cccd_hal_iso7816.h"

#include "cccd.h"

bool HAL_ISO7816_IsReady(const ISO7816_HandleTypeDef *card) {
  if (card == NULL || card->Instance == 0) {
    return false;
  }
  const ISO7816_TypeDef *const regs = (const ISO7816_TypeDef *)card->Instance;
  const uint32_t ready = CCCD_BIT(ISO7816_STATUS_SESSION_ACTIVE_BIT) |
                         CCCD_BIT(ISO7816_STATUS_ATR_DONE_BIT);
  return (regs->STATUS & ready) == ready;
}

bool HAL_ISO7816_HasRxByte(const ISO7816_HandleTypeDef *hcard) {
  if (hcard == NULL || hcard->Instance == 0) {
    return false;
  }
  const ISO7816_TypeDef *const regs = (const ISO7816_TypeDef *)hcard->Instance;
  const uint32_t ready = CCCD_BIT(ISO7816_STATUS_SESSION_ACTIVE_BIT) |
                         CCCD_BIT(ISO7816_STATUS_ATR_DONE_BIT) |
                         CCCD_BIT(ISO7816_STATUS_RX_READY_BIT);
  return (regs->STATUS & ready) == ready;
}

static HAL_StatusTypeDef wait_ready(const ISO7816_TypeDef *regs, uint32_t ready) {
  const uint32_t active = CCCD_BIT(ISO7816_STATUS_SESSION_ACTIVE_BIT);
  const uint32_t check = active | CCCD_BIT(ISO7816_STATUS_RX_OVERRUN_BIT);
  for (;;) {
    const uint32_t status = regs->STATUS;
    if ((status & check) != active) {
      return HAL_ERROR;
    }
    if ((status & ready) != 0u) {
      return HAL_OK;
    }
  }
}

HAL_StatusTypeDef HAL_ISO7816_Receive(const ISO7816_HandleTypeDef *card,
                                      uint8_t *data, size_t length) {
  if (card == NULL || card->Instance == 0 || (data == NULL && length != 0)) {
    return HAL_ERROR;
  }
  ISO7816_TypeDef *const regs = (ISO7816_TypeDef *)card->Instance;
  const uint32_t rx_valid = CCCD_BIT(ISO7816_RX_DATA_VALID_BIT);
  const uint32_t rx_check = rx_valid | CCCD_BIT(ISO7816_RX_DATA_ERROR_BIT);
  for (size_t i = 0; i < length; ++i) {
    if (wait_ready(regs, CCCD_BIT(ISO7816_STATUS_RX_READY_BIT)) != HAL_OK) {
      return HAL_ERROR;
    }
    const uint32_t word = regs->RX_DATA;
    if ((word & rx_check) != rx_valid) {
      return HAL_ERROR;
    }
    data[i] = (uint8_t)(word & ISO7816_RX_DATA_BYTE_MASK);
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ISO7816_Transmit(const ISO7816_HandleTypeDef *card,
                                       const uint8_t *data, size_t length) {
  if (card == NULL || card->Instance == 0 || (data == NULL && length != 0)) {
    return HAL_ERROR;
  }
  ISO7816_TypeDef *const regs = (ISO7816_TypeDef *)card->Instance;
  for (size_t i = 0; i < length; ++i) {
    if (wait_ready(regs, CCCD_BIT(ISO7816_STATUS_TX_READY_BIT)) != HAL_OK) {
      return HAL_ERROR;
    }
    regs->TX_DATA = (uint32_t)data[i] & ISO7816_TX_DATA_BYTE_MASK;
  }
  return HAL_OK;
}
