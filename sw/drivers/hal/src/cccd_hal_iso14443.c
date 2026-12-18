#include "cccd_hal_iso14443.h"

#include "cccd_hal_internal.h"

static void write_uid_regs(ISO14443_TypeDef *regs, uint16_t atqa, uint8_t sak,
                           const uint8_t *uid, uint8_t uid_len) {
  regs->ATQA = (uint32_t)atqa & ISO14443_ATQA_MASK;
  regs->SAK = (uint32_t)sak & ISO14443_SAK_MASK;
  regs->UID0 = hal_load_le32(uid);
  if (uid_len == 7u) {
    regs->UID1 = ((uint32_t)uid[4] | ((uint32_t)uid[5] << 8) |
                  ((uint32_t)uid[6] << 16)) &
                 ISO14443_UID1_MASK;
  } else {
    regs->UID1 = 0u;
  }
}

static HAL_StatusTypeDef wait_status_field_on(const ISO14443_TypeDef *regs,
                                              uint32_t mask, uint32_t value) {
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = regs->STATUS;
    if ((status & CCCD_BIT(ISO14443_STATUS_FIELD_ON_BIT)) == 0u) {
      return HAL_ERROR;
    }
    if ((status & mask) == value) {
      return HAL_OK;
    }
  }
  return HAL_TIMEOUT;
}

HAL_StatusTypeDef HAL_ISO14443_Init(const ISO14443_HandleTypeDef *handle,
                                    const ISO14443_ConfigTypeDef *config) {
  if (handle == NULL || handle->Instance == 0u || config == NULL) {
    return HAL_ERROR;
  }
  if (config->UidLen != 4u && config->UidLen != 7u) {
    return HAL_ERROR;
  }

  ISO14443_TypeDef *const regs = (ISO14443_TypeDef *)handle->Instance;
  write_uid_regs(regs, config->Atqa, config->Sak, config->Uid, config->UidLen);

  uint32_t ctrl = CCCD_BIT(ISO14443_CTRL_ENABLE_BIT) |
                  CCCD_BIT(ISO14443_CTRL_CLEAR_RX_BIT) |
                  CCCD_BIT(ISO14443_CTRL_CLEAR_TX_BIT);
  if (config->AutoAnticoll) {
    ctrl |= CCCD_BIT(ISO14443_CTRL_AUTO_ANTICOLL_BIT);
  }
  if (config->AutoCrcTx) {
    ctrl |= CCCD_BIT(ISO14443_CTRL_AUTO_CRC_TX_BIT);
  }
  if (config->UidLen == 7u) {
    ctrl |= CCCD_BIT(ISO14443_CTRL_UID_7BYTE_BIT);
  }
  regs->CTRL = ctrl;
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ISO14443_ConfigureUid(const ISO14443_HandleTypeDef *handle,
                                            uint16_t atqa, uint8_t sak,
                                            const uint8_t *uid, uint8_t uid_len) {
  if (handle == NULL || handle->Instance == 0u || uid == NULL) {
    return HAL_ERROR;
  }
  if (uid_len != 4u && uid_len != 7u) {
    return HAL_ERROR;
  }

  ISO14443_TypeDef *const regs = (ISO14443_TypeDef *)handle->Instance;
  write_uid_regs(regs, atqa, sak, uid, uid_len);

  uint32_t ctrl = regs->CTRL & ISO14443_CTRL_CONFIG_MASK;
  if (uid_len == 7u) {
    ctrl |= CCCD_BIT(ISO14443_CTRL_UID_7BYTE_BIT);
  } else {
    ctrl &= ~CCCD_BIT(ISO14443_CTRL_UID_7BYTE_BIT);
  }
  regs->CTRL = ctrl;
  return HAL_OK;
}

bool HAL_ISO14443_IsFieldOn(const ISO14443_HandleTypeDef *handle) {
  if (handle == NULL || handle->Instance == 0u) {
    return false;
  }
  const ISO14443_TypeDef *const regs = (const ISO14443_TypeDef *)handle->Instance;
  return (regs->STATUS & CCCD_BIT(ISO14443_STATUS_FIELD_ON_BIT)) != 0u;
}

bool HAL_ISO14443_IsActive(const ISO14443_HandleTypeDef *handle) {
  if (handle == NULL || handle->Instance == 0u) {
    return false;
  }
  const ISO14443_TypeDef *const regs = (const ISO14443_TypeDef *)handle->Instance;
  return (regs->STATUS & CCCD_BIT(ISO14443_STATUS_ACTIVE_BIT)) != 0u;
}

uint8_t HAL_ISO14443_GetState(const ISO14443_HandleTypeDef *handle) {
  if (handle == NULL || handle->Instance == 0u) {
    return (uint8_t)ISO14443_STATE_POWER_OFF;
  }
  const ISO14443_TypeDef *const regs = (const ISO14443_TypeDef *)handle->Instance;
  return (uint8_t)CCCD_FIELD_GET(regs->STATUS, ISO14443_STATUS_STATE_MASK,
                                 ISO14443_STATUS_STATE_SHIFT);
}

bool HAL_ISO14443_HasRxFrame(const ISO14443_HandleTypeDef *handle) {
  if (handle == NULL || handle->Instance == 0u) {
    return false;
  }
  const ISO14443_TypeDef *const regs = (const ISO14443_TypeDef *)handle->Instance;
  return (regs->STATUS & CCCD_BIT(ISO14443_STATUS_RX_FRAME_READY_BIT)) != 0u;
}

uint32_t HAL_ISO14443_GetFdtCycles(const ISO14443_HandleTypeDef *handle) {
  if (handle == NULL || handle->Instance == 0u) {
    return 0u;
  }
  const ISO14443_TypeDef *const regs = (const ISO14443_TypeDef *)handle->Instance;
  return regs->FDT_CYCLES;
}

HAL_StatusTypeDef HAL_ISO14443_GoHalt(const ISO14443_HandleTypeDef *handle) {
  if (handle == NULL || handle->Instance == 0u) {
    return HAL_ERROR;
  }
  ISO14443_TypeDef *const regs = (ISO14443_TypeDef *)handle->Instance;
  const uint32_t ctrl = regs->CTRL & ISO14443_CTRL_CONFIG_MASK;
  regs->CTRL = ctrl | CCCD_BIT(ISO14443_CTRL_GO_HALT_BIT);
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ISO14443_RecvFrame(const ISO14443_HandleTypeDef *handle,
                                         uint8_t *buf, size_t max_len,
                                         size_t *out_len, bool *crc_ok,
                                         bool *parity_err) {
  if (handle == NULL || handle->Instance == 0u || out_len == NULL ||
      (buf == NULL && max_len != 0u)) {
    return HAL_ERROR;
  }

  ISO14443_TypeDef *const regs = (ISO14443_TypeDef *)handle->Instance;
  const uint32_t status = regs->STATUS;
  if ((status & CCCD_BIT(ISO14443_STATUS_RX_FRAME_READY_BIT)) == 0u) {
    *out_len = 0u;
    return HAL_ERROR;
  }

  if (crc_ok != NULL) {
    *crc_ok = (status & CCCD_BIT(ISO14443_STATUS_RX_CRC_OK_BIT)) != 0u;
  }
  if (parity_err != NULL) {
    *parity_err = (status & CCCD_BIT(ISO14443_STATUS_RX_PARITY_ERR_BIT)) != 0u;
  }
  const bool overrun = (status & CCCD_BIT(ISO14443_STATUS_RX_OVERRUN_BIT)) != 0u;

  const uint32_t rx_info = regs->RX_INFO;
  const size_t rx_len = (size_t)CCCD_FIELD_GET(rx_info, ISO14443_RX_INFO_LEN_MASK,
                                               ISO14443_RX_INFO_LEN_SHIFT);

  size_t popped = 0u;
  for (size_t i = 0u; i < rx_len; ++i) {
    const uint32_t word = regs->RX_DATA;
    if ((word & CCCD_BIT(ISO14443_RX_DATA_VALID_BIT)) == 0u) {
      break;
    }
    if (i < max_len) {
      buf[i] = (uint8_t)(word & ISO14443_RX_DATA_BYTE_MASK);
    }
    ++popped;
  }

  const uint32_t ctrl = regs->CTRL & ISO14443_CTRL_CONFIG_MASK;
  regs->CTRL = ctrl | CCCD_BIT(ISO14443_CTRL_CLEAR_RX_BIT);

  /* Ensure RX_FRAME_READY clears across clock domains before returning. */
  (void)hal_wait_bits(&regs->STATUS, CCCD_BIT(ISO14443_STATUS_RX_FRAME_READY_BIT),
                      0u, 0u);

  if (overrun || rx_len > max_len) {
    *out_len = 0u;
    return HAL_ERROR;
  }

  *out_len = popped;
  return HAL_OK;
}

HAL_StatusTypeDef HAL_ISO14443_SendFrame(const ISO14443_HandleTypeDef *handle,
                                         const uint8_t *buf, size_t len,
                                         bool halt_after_tx) {
  if (handle == NULL || handle->Instance == 0u || (buf == NULL && len != 0u)) {
    return HAL_ERROR;
  }

  ISO14443_TypeDef *const regs = (ISO14443_TypeDef *)handle->Instance;
  HAL_StatusTypeDef st =
      wait_status_field_on(regs, CCCD_BIT(ISO14443_STATUS_TX_BUSY_BIT), 0u);
  if (st != HAL_OK) {
    return st;
  }

  for (size_t i = 0u; i < len; ++i) {
    st = wait_status_field_on(regs, CCCD_BIT(ISO14443_STATUS_TX_READY_BIT),
                              CCCD_BIT(ISO14443_STATUS_TX_READY_BIT));
    if (st != HAL_OK) {
      return st;
    }
    regs->TX_DATA = (uint32_t)buf[i] & ISO14443_TX_DATA_BYTE_MASK;
  }

  uint32_t cmd = CCCD_BIT(ISO14443_TX_CMD_START_BIT);
  if (halt_after_tx) {
    cmd |= CCCD_BIT(ISO14443_TX_CMD_HALT_AFTER_TX_BIT);
  }
  regs->TX_CMD = cmd;
  return HAL_OK;
}
