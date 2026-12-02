#include "honhon_hal_aes.h"

#include "honhon_hal_internal.h"
#include "hw/top/aes_regs.h"

static HAL_StatusTypeDef wait_aes(mmio_region_t region, unsigned bit) {
  const uint32_t mask = 1u << bit;
  const uint32_t alerts = (1u << AES_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT) |
                          (1u << AES_STATUS_ALERT_FATAL_FAULT_BIT);
  return hal_wait_bits(region, AES_STATUS_REG_OFFSET, mask, mask, alerts);
}

HAL_StatusTypeDef HAL_AES_Init(const AES_HandleTypeDef *aes,
                               const uint8_t *key_share0, const uint8_t *key_share1,
                               size_t key_length, const uint8_t iv[HAL_AES_BLOCK_BYTES]) {
  if (aes == NULL || aes->Instance == 0 || key_share0 == NULL ||
      (aes->Mode != HAL_AES_ECB && iv == NULL)) {
    return HAL_ERROR;
  }

  static const uint32_t modes[] = {
      [HAL_AES_ECB] = AES_CTRL_SHADOWED_MODE_VALUE_AES_ECB,
      [HAL_AES_CBC] = AES_CTRL_SHADOWED_MODE_VALUE_AES_CBC,
      [HAL_AES_CFB] = AES_CTRL_SHADOWED_MODE_VALUE_AES_CFB,
      [HAL_AES_OFB] = AES_CTRL_SHADOWED_MODE_VALUE_AES_OFB,
      [HAL_AES_CTR] = AES_CTRL_SHADOWED_MODE_VALUE_AES_CTR,
  };
  if ((unsigned)aes->Mode >= sizeof(modes) / sizeof(modes[0])) {
    return HAL_ERROR;
  }
  uint32_t operation;
  switch (aes->Operation) {
    case HAL_AES_ENCRYPT: operation = AES_CTRL_SHADOWED_OPERATION_VALUE_AES_ENC; break;
    case HAL_AES_DECRYPT: operation = AES_CTRL_SHADOWED_OPERATION_VALUE_AES_DEC; break;
    default: return HAL_ERROR;
  }
  uint32_t key_size;
  switch (key_length) {
    case 16: key_size = AES_CTRL_SHADOWED_KEY_LEN_VALUE_AES_128; break;
    case 24: key_size = AES_CTRL_SHADOWED_KEY_LEN_VALUE_AES_192; break;
    case 32: key_size = AES_CTRL_SHADOWED_KEY_LEN_VALUE_AES_256; break;
    default: return HAL_ERROR;
  }

  const mmio_region_t region = mmio_region_from_addr(aes->Instance);
  HAL_StatusTypeDef status = wait_aes(region, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  if (mmio_region_read32(region, AES_CTRL_AUX_REGWEN_REG_OFFSET) != 0) {
    mmio_region_write32_shadowed(
        region, AES_CTRL_AUX_SHADOWED_REG_OFFSET,
        1u << AES_CTRL_AUX_SHADOWED_KEY_TOUCH_FORCES_RESEED_BIT);
    mmio_region_write32(region, AES_CTRL_AUX_REGWEN_REG_OFFSET, 0);
  }

  // Select automatic operation. Writing the last input word starts the block.
  uint32_t control = bitfield_field32_write(0, AES_CTRL_SHADOWED_OPERATION_FIELD, operation);
  control = bitfield_field32_write(control, AES_CTRL_SHADOWED_MODE_FIELD, modes[aes->Mode]);
  control = bitfield_field32_write(control, AES_CTRL_SHADOWED_KEY_LEN_FIELD, key_size);
  control = bitfield_field32_write(control, AES_CTRL_SHADOWED_PRNG_RESEED_RATE_FIELD,
                                   AES_CTRL_SHADOWED_PRNG_RESEED_RATE_VALUE_PER_1);
  mmio_region_write32_shadowed(region, AES_CTRL_SHADOWED_REG_OFFSET, control);
  status = wait_aes(region, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }

  for (size_t word = 0; word < AES_KEY_SHARE0_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    const uint32_t value = offset < key_length ? hal_load_le32(key_share0 + offset) : 0;
    mmio_region_write32(region, AES_KEY_SHARE0_0_REG_OFFSET + offset, value);
  }
  for (size_t word = 0; word < AES_KEY_SHARE1_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    const uint32_t value = key_share1 != NULL && offset < key_length
                               ? hal_load_le32(key_share1 + offset) : 0;
    mmio_region_write32(region, AES_KEY_SHARE1_0_REG_OFFSET + offset, value);
  }
  status = wait_aes(region, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK || aes->Mode == HAL_AES_ECB) {
    return status;
  }
  for (size_t i = 0; i < HAL_AES_BLOCK_BYTES; i += sizeof(uint32_t)) {
    mmio_region_write32(region, AES_IV_0_REG_OFFSET + i, hal_load_le32(iv + i));
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_AES_ProcessBlock(const AES_HandleTypeDef *aes,
                                       const uint8_t input[HAL_AES_BLOCK_BYTES],
                                       uint8_t output[HAL_AES_BLOCK_BYTES]) {
  if (aes == NULL || aes->Instance == 0 || input == NULL || output == NULL) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(aes->Instance);
  HAL_StatusTypeDef status = wait_aes(region, AES_STATUS_INPUT_READY_BIT);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t i = 0; i < HAL_AES_BLOCK_BYTES; i += sizeof(uint32_t)) {
    mmio_region_write32(region, AES_DATA_IN_0_REG_OFFSET + i, hal_load_le32(input + i));
  }
  status = wait_aes(region, AES_STATUS_OUTPUT_VALID_BIT);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t i = 0; i < HAL_AES_BLOCK_BYTES; i += sizeof(uint32_t)) {
    hal_store_le32(output + i, mmio_region_read32(region, AES_DATA_OUT_0_REG_OFFSET + i));
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_AES_Reseed(const AES_HandleTypeDef *aes) {
  if (aes == NULL || aes->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(aes->Instance);
  HAL_StatusTypeDef status = wait_aes(region, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  mmio_region_write32(region, AES_TRIGGER_REG_OFFSET, 1u << AES_TRIGGER_PRNG_RESEED_BIT);
  return wait_aes(region, AES_STATUS_IDLE_BIT);
}

HAL_StatusTypeDef HAL_AES_Clear(const AES_HandleTypeDef *aes) {
  if (aes == NULL || aes->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(aes->Instance);
  HAL_StatusTypeDef status = wait_aes(region, AES_STATUS_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  mmio_region_write32_shadowed(region, AES_CTRL_SHADOWED_REG_OFFSET,
      AES_CTRL_SHADOWED_REG_RESVAL | (1u << AES_CTRL_SHADOWED_MANUAL_OPERATION_BIT));
  mmio_region_write32(region, AES_TRIGGER_REG_OFFSET,
                      (1u << AES_TRIGGER_KEY_IV_DATA_IN_CLEAR_BIT) |
                      (1u << AES_TRIGGER_DATA_OUT_CLEAR_BIT));
  return wait_aes(region, AES_STATUS_IDLE_BIT);
}
