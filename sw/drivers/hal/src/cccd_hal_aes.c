#include "cccd_hal_aes.h"

#include "cccd_hal_internal.h"

static HAL_StatusTypeDef wait_aes(const AES_TypeDef *regs, unsigned bit) {
  const uint32_t mask = CCCD_BIT(bit);
  const uint32_t alerts = CCCD_BIT(AES_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT) |
                          CCCD_BIT(AES_STATUS_ALERT_FATAL_FAULT_BIT);
  return hal_wait_bits(&regs->STATUS, mask, mask, alerts);
}

HAL_StatusTypeDef HAL_AES_Init(const AES_HandleTypeDef *aes,
                               const uint8_t *key_share0, const uint8_t *key_share1,
                               size_t key_length, const uint8_t iv[HAL_AES_BLOCK_BYTES]) {
  if (aes == NULL || aes->Instance == 0 || key_share0 == NULL ||
      (aes->Mode != HAL_AES_ECB && iv == NULL)) {
    return HAL_ERROR;
  }

  static const uint32_t modes[] = {
      [HAL_AES_ECB] = AES_CTRL_SHADOWED_MODE_ECB,
      [HAL_AES_CBC] = AES_CTRL_SHADOWED_MODE_CBC,
      [HAL_AES_CFB] = AES_CTRL_SHADOWED_MODE_CFB,
      [HAL_AES_OFB] = AES_CTRL_SHADOWED_MODE_OFB,
      [HAL_AES_CTR] = AES_CTRL_SHADOWED_MODE_CTR,
  };
  if ((unsigned)aes->Mode >= sizeof(modes) / sizeof(modes[0])) {
    return HAL_ERROR;
  }
  uint32_t operation;
  switch (aes->Operation) {
    case HAL_AES_ENCRYPT: operation = AES_CTRL_SHADOWED_OPERATION_ENC; break;
    case HAL_AES_DECRYPT: operation = AES_CTRL_SHADOWED_OPERATION_DEC; break;
    default: return HAL_ERROR;
  }
  uint32_t key_size;
  switch (key_length) {
    case 16: key_size = AES_CTRL_SHADOWED_KEY_LEN_128; break;
    case 24: key_size = AES_CTRL_SHADOWED_KEY_LEN_192; break;
    case 32: key_size = AES_CTRL_SHADOWED_KEY_LEN_256; break;
    default: return HAL_ERROR;
  }

  AES_TypeDef *const regs = (AES_TypeDef *)aes->Instance;
  HAL_StatusTypeDef status = wait_aes(regs, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  if (regs->CTRL_AUX_REGWEN != 0u) {
    cccd_write_shadowed(&regs->CTRL_AUX_SHADOWED,
                        CCCD_BIT(AES_CTRL_AUX_SHADOWED_KEY_TOUCH_FORCES_RESEED_BIT));
    regs->CTRL_AUX_REGWEN = 0u;
  }

  // Select automatic operation. Writing the last input word starts the block.
  const uint32_t control =
      CCCD_FIELD_PREP(AES_CTRL_SHADOWED_OPERATION_MASK,
                      AES_CTRL_SHADOWED_OPERATION_SHIFT, operation) |
      CCCD_FIELD_PREP(AES_CTRL_SHADOWED_MODE_MASK,
                      AES_CTRL_SHADOWED_MODE_SHIFT, modes[aes->Mode]) |
      CCCD_FIELD_PREP(AES_CTRL_SHADOWED_KEY_LEN_MASK,
                      AES_CTRL_SHADOWED_KEY_LEN_SHIFT, key_size) |
      CCCD_FIELD_PREP(AES_CTRL_SHADOWED_PRNG_RESEED_RATE_MASK,
                      AES_CTRL_SHADOWED_PRNG_RESEED_RATE_SHIFT,
                      AES_CTRL_SHADOWED_PRNG_RESEED_RATE_PER_1);
  cccd_write_shadowed(&regs->CTRL_SHADOWED, control);
  status = wait_aes(regs, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }

  for (size_t word = 0; word < AES_PARAM_NUM_REGS_KEY; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    regs->KEY_SHARE0[word] = offset < key_length ? hal_load_le32(key_share0 + offset) : 0u;
  }
  for (size_t word = 0; word < AES_PARAM_NUM_REGS_KEY; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    regs->KEY_SHARE1[word] =
        key_share1 != NULL && offset < key_length ? hal_load_le32(key_share1 + offset) : 0u;
  }
  status = wait_aes(regs, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK || aes->Mode == HAL_AES_ECB) {
    return status;
  }
  for (size_t word = 0; word < AES_PARAM_NUM_REGS_IV; ++word) {
    regs->IV[word] = hal_load_le32(iv + word * sizeof(uint32_t));
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_AES_ProcessBlock(const AES_HandleTypeDef *aes,
                                       const uint8_t input[HAL_AES_BLOCK_BYTES],
                                       uint8_t output[HAL_AES_BLOCK_BYTES]) {
  if (aes == NULL || aes->Instance == 0 || input == NULL || output == NULL) {
    return HAL_ERROR;
  }
  AES_TypeDef *const regs = (AES_TypeDef *)aes->Instance;
  HAL_StatusTypeDef status = wait_aes(regs, AES_STATUS_INPUT_READY_BIT);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t word = 0; word < AES_PARAM_NUM_REGS_DATA; ++word) {
    regs->DATA_IN[word] = hal_load_le32(input + word * sizeof(uint32_t));
  }
  status = wait_aes(regs, AES_STATUS_OUTPUT_VALID_BIT);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t word = 0; word < AES_PARAM_NUM_REGS_DATA; ++word) {
    hal_store_le32(output + word * sizeof(uint32_t), regs->DATA_OUT[word]);
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_AES_Reseed(const AES_HandleTypeDef *aes) {
  if (aes == NULL || aes->Instance == 0) {
    return HAL_ERROR;
  }
  AES_TypeDef *const regs = (AES_TypeDef *)aes->Instance;
  HAL_StatusTypeDef status = wait_aes(regs, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  regs->TRIGGER = CCCD_BIT(AES_TRIGGER_PRNG_RESEED_BIT);
  return wait_aes(regs, AES_STATUS_IDLE_BIT);
}

HAL_StatusTypeDef HAL_AES_Clear(const AES_HandleTypeDef *aes) {
  if (aes == NULL || aes->Instance == 0) {
    return HAL_ERROR;
  }
  AES_TypeDef *const regs = (AES_TypeDef *)aes->Instance;
  HAL_StatusTypeDef status = wait_aes(regs, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  cccd_write_shadowed(&regs->CTRL_SHADOWED,
                      AES_CTRL_SHADOWED_RESVAL |
                          CCCD_BIT(AES_CTRL_SHADOWED_MANUAL_OPERATION_BIT));
  regs->TRIGGER = CCCD_BIT(AES_TRIGGER_KEY_IV_DATA_IN_CLEAR_BIT) |
                  CCCD_BIT(AES_TRIGGER_DATA_OUT_CLEAR_BIT);
  return wait_aes(regs, AES_STATUS_IDLE_BIT);
}
