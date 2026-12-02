#include "honhon_hal_hmac.h"

#include "honhon_hal_internal.h"
#include "hw/top/hmac_regs.h"

static uint32_t digest_size(HMAC_AlgorithmTypeDef algorithm) {
  switch (algorithm) {
    case HAL_HMAC_SHA256: return HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_256;
    case HAL_HMAC_SHA384: return HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_384;
    case HAL_HMAC_SHA512: return HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_512;
    default: return HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_NONE;
  }
}

static void load_hmac_key(mmio_region_t region, const uint8_t *key, size_t length) {
  // The first byte of each key word occupies its most significant byte.
  for (size_t i = 0; i < HMAC_KEY_MULTIREG_COUNT; ++i) {
    uint32_t word = 0;
    for (size_t j = 0; j < sizeof(word); ++j) {
      const size_t offset = i * sizeof(word) + j;
      word = (word << 8) | (offset < length ? key[offset] : 0);
    }
    mmio_region_write32(region, HMAC_KEY_0_REG_OFFSET + i * sizeof(word), word);
  }
}

static HAL_StatusTypeDef hmac_run(const HMAC_HandleTypeDef *hmac,
                                  HMAC_AlgorithmTypeDef algorithm,
                                  const uint8_t *key, size_t key_length, bool keyed,
                                  const uint8_t *message, size_t length, uint8_t *digest) {
  const uint32_t size = digest_size(algorithm);
  if (hmac == NULL || hmac->Instance == 0 || digest == NULL ||
      (message == NULL && length != 0) || size == HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_NONE) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(hmac->Instance);
  const uint32_t idle = 1u << HMAC_STATUS_HMAC_IDLE_BIT;
  HAL_StatusTypeDef status =
      hal_wait_bits(region, HMAC_STATUS_REG_OFFSET, idle, idle, 0);
  if (status != HAL_OK) {
    return status;
  }

  const uint32_t done = 1u << HMAC_INTR_STATE_HMAC_DONE_BIT;
  const uint32_t error = 1u << HMAC_INTR_STATE_HMAC_ERR_BIT;
  mmio_region_write32(region, HMAC_CFG_REG_OFFSET, HMAC_CFG_REG_RESVAL);
  mmio_region_write32(region, HMAC_INTR_STATE_REG_OFFSET, done | error);
  uint32_t config = bitfield_field32_write(
      HMAC_CFG_REG_RESVAL, HMAC_CFG_DIGEST_SIZE_FIELD, size);
  if (keyed) {
    load_hmac_key(region, key, key_length);
    // HMAC zero-pads the normalized key to the SHA-2 block size.
    config = bitfield_field32_write(
        config, HMAC_CFG_KEY_LENGTH_FIELD, algorithm == HAL_HMAC_SHA256
            ? HMAC_CFG_KEY_LENGTH_VALUE_KEY_512 : HMAC_CFG_KEY_LENGTH_VALUE_KEY_1024);
    config |= 1u << HMAC_CFG_HMAC_EN_BIT;
  }
  mmio_region_write32(region, HMAC_CFG_REG_OFFSET, config | (1u << HMAC_CFG_SHA_EN_BIT));
  mmio_region_write32(region, HMAC_CMD_REG_OFFSET, 1u << HMAC_CMD_HASH_START_BIT);
  for (size_t i = 0; i < length; ++i) {
    // TL-UL applies backpressure when the input packer is full.
    mmio_region_write8(region, HMAC_MSG_FIFO_REG_OFFSET, message[i]);
  }
  mmio_region_write32(region, HMAC_CMD_REG_OFFSET, 1u << HMAC_CMD_HASH_PROCESS_BIT);

  status = hal_wait_bits(region, HMAC_INTR_STATE_REG_OFFSET, done, done, error);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t i = 0; i < (size_t)algorithm; i += sizeof(uint32_t)) {
    const uint32_t word = mmio_region_read32(region, HMAC_DIGEST_0_REG_OFFSET + i);
    hal_store_le32(digest + i, __builtin_bswap32(word));
  }
  mmio_region_write32(region, HMAC_INTR_STATE_REG_OFFSET, done);
  if (keyed) {
    mmio_region_write32(region, HMAC_CFG_REG_OFFSET, HMAC_CFG_REG_RESVAL);
    mmio_region_write32(region, HMAC_WIPE_SECRET_REG_OFFSET, 0);
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_HMAC_Hash(const HMAC_HandleTypeDef *hmac,
                                HMAC_AlgorithmTypeDef algorithm,
                                const uint8_t *message, size_t length, uint8_t *digest) {
  return hmac_run(hmac, algorithm, NULL, 0, false, message, length, digest);
}

HAL_StatusTypeDef HAL_HMAC_Compute(const HMAC_HandleTypeDef *hmac,
                                   HMAC_AlgorithmTypeDef algorithm,
                                   const uint8_t *key, size_t key_length,
                                   const uint8_t *message, size_t length, uint8_t *digest) {
  if (key == NULL && key_length != 0) {
    return HAL_ERROR;
  }
  const size_t block_length = algorithm == HAL_HMAC_SHA256 ? 64 : 128;
  uint8_t normalized[HAL_HMAC_SHA512];
  if (key_length > block_length) {
    const HAL_StatusTypeDef status = HAL_HMAC_Hash(hmac, algorithm, key, key_length, normalized);
    if (status != HAL_OK) {
      return status;
    }
    key = normalized;
    key_length = (size_t)algorithm;
  }
  return hmac_run(hmac, algorithm, key, key_length, true, message, length, digest);
}
