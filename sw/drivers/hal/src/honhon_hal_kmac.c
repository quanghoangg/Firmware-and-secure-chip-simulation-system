#include "honhon_hal_kmac.h"

#include "honhon_hal_internal.h"
#include "hw/top/kmac_regs.h"

typedef struct {
  uint32_t mode;
  uint32_t strength;
  size_t rate;
  size_t digest_length;
} KmacConfig;

static const KmacConfig kModes[] = {
    [HAL_KMAC_SHA3_224] = {KMAC_CFG_SHADOWED_MODE_VALUE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L224, 144, 28},
    [HAL_KMAC_SHA3_256] = {KMAC_CFG_SHADOWED_MODE_VALUE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L256, 136, 32},
    [HAL_KMAC_SHA3_384] = {KMAC_CFG_SHADOWED_MODE_VALUE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L384, 104, 48},
    [HAL_KMAC_SHA3_512] = {KMAC_CFG_SHADOWED_MODE_VALUE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L512, 72, 64},
    [HAL_KMAC_SHAKE128] = {KMAC_CFG_SHADOWED_MODE_VALUE_SHAKE,
                           KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L128, 168, 0},
    [HAL_KMAC_SHAKE256] = {KMAC_CFG_SHADOWED_MODE_VALUE_SHAKE,
                           KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L256, 136, 0},
    [HAL_KMAC_128] = {KMAC_CFG_SHADOWED_MODE_VALUE_CSHAKE,
                      KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L128, 168, 0},
    [HAL_KMAC_256] = {KMAC_CFG_SHADOWED_MODE_VALUE_CSHAKE,
                      KMAC_CFG_SHADOWED_KSTRENGTH_VALUE_L256, 136, 0},
};

static HAL_StatusTypeDef wait_kmac(mmio_region_t region, unsigned bit) {
  const uint32_t alerts = (1u << KMAC_STATUS_ALERT_FATAL_FAULT_BIT) |
                          (1u << KMAC_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT);
  const uint32_t error = 1u << KMAC_INTR_STATE_KMAC_ERR_BIT;
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = mmio_region_read32(region, KMAC_STATUS_REG_OFFSET);
    if ((status & alerts) != 0 ||
        (mmio_region_read32(region, KMAC_INTR_STATE_REG_OFFSET) & error) != 0) {
      return HAL_ERROR;
    }
    if (bitfield_bit32_read(status, bit)) {
      return HAL_OK;
    }
  }
  return HAL_TIMEOUT;
}

HAL_StatusTypeDef HAL_KMAC_Init(const KMAC_HandleTypeDef *kmac) {
  if (kmac == NULL || kmac->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(kmac->Instance);
  const HAL_StatusTypeDef status = wait_kmac(region, KMAC_STATUS_SHA3_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  // EDN mode (zero), boot entropy disabled, refresh after each keyed operation.
  const uint32_t config = bitfield_field32_write(
      0, KMAC_ENTROPY_CFG_SHADOWED_EDN_MODE_REFRESH_THRESHOLD_FIELD, 1);
  mmio_region_write32_shadowed(region, KMAC_ENTROPY_CFG_SHADOWED_REG_OFFSET, config);
  return wait_kmac(region, KMAC_STATUS_ENTROPY_READY_BIT);
}

static void configure_kmac(mmio_region_t region, const KmacConfig *mode, bool keyed) {
  uint32_t config = bitfield_field32_write(
      KMAC_CFG_SHADOWED_REG_RESVAL, KMAC_CFG_SHADOWED_MODE_FIELD, mode->mode);
  config = bitfield_field32_write(config, KMAC_CFG_SHADOWED_KSTRENGTH_FIELD, mode->strength);
  if (keyed) {
    config |= 1u << KMAC_CFG_SHADOWED_KMAC_EN_BIT;
  }
  mmio_region_write32_shadowed(region, KMAC_CFG_SHADOWED_REG_OFFSET, config);
}

static void load_key(mmio_region_t region, const uint8_t *key_share0,
                      const uint8_t *key_share1, size_t key_length) {
  for (size_t word = 0; word < KMAC_KEY_SHARE0_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    mmio_region_write32(region, KMAC_KEY_SHARE0_0_REG_OFFSET + offset,
                        offset < key_length ? hal_load_le32(key_share0 + offset) : 0);
  }
  for (size_t word = 0; word < KMAC_KEY_SHARE1_MULTIREG_COUNT; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    mmio_region_write32(region, KMAC_KEY_SHARE1_0_REG_OFFSET + offset,
                        key_share1 != NULL && offset < key_length
                            ? hal_load_le32(key_share1 + offset) : 0);
  }
}

static void load_prefix(mmio_region_t region, const uint8_t *custom, size_t length) {
  uint8_t prefix[KMAC_PREFIX_MULTIREG_COUNT * sizeof(uint32_t)];
  // SP 800-185 encode_string("KMAC") followed by encode_string(custom).
  prefix[0] = 1;
  prefix[1] = 32;
  prefix[2] = 'K';
  prefix[3] = 'M';
  prefix[4] = 'A';
  prefix[5] = 'C';
  const size_t bits = length * 8;
  size_t count = 6;
  prefix[count++] = bits < 256 ? 1 : 2;
  if (bits >= 256) {
    prefix[count++] = (uint8_t)(bits >> 8);
  }
  prefix[count++] = (uint8_t)bits;
  for (size_t i = 0; i < length; ++i) {
    prefix[count++] = custom[i];
  }
  for (size_t i = count; i < sizeof(prefix); ++i) {
    prefix[i] = 0;
  }
  for (size_t i = 0; i < sizeof(prefix); i += sizeof(uint32_t)) {
    mmio_region_write32(region, KMAC_PREFIX_0_REG_OFFSET + i, hal_load_le32(prefix + i));
  }
}

static void write_output_length(mmio_region_t region, uint32_t bits) {
  unsigned bytes = 1;
  for (uint32_t remaining = bits >> 8; remaining != 0; remaining >>= 8) {
    ++bytes;
  }
  // SP 800-185 right_encode(output length in bits).
  for (unsigned i = bytes; i > 0; --i) {
    mmio_region_write8(region, KMAC_MSG_FIFO_REG_OFFSET, (uint8_t)(bits >> (8 * (i - 1))));
  }
  mmio_region_write8(region, KMAC_MSG_FIFO_REG_OFFSET, (uint8_t)bytes);
}

static HAL_StatusTypeDef run_kmac(mmio_region_t region, const KmacConfig *mode,
                                  bool keyed, const uint8_t *message, size_t length,
                                  uint8_t *digest, size_t digest_length) {
  mmio_region_write32(region, KMAC_INTR_STATE_REG_OFFSET, 1u << KMAC_INTR_STATE_KMAC_DONE_BIT);
  mmio_region_write32(region, KMAC_CMD_REG_OFFSET, KMAC_CMD_CMD_VALUE_START);
  for (size_t i = 0; i < length; ++i) {
    mmio_region_write8(region, KMAC_MSG_FIFO_REG_OFFSET, message[i]);
  }
  if (keyed) {
    write_output_length(region, digest_length * 8);
  }
  mmio_region_write32(region, KMAC_CMD_REG_OFFSET, KMAC_CMD_CMD_VALUE_PROCESS);

  for (size_t remaining = digest_length; remaining != 0;) {
    const HAL_StatusTypeDef status = wait_kmac(region, KMAC_STATUS_SHA3_SQUEEZE_BIT);
    if (status != HAL_OK) {
      return status;
    }
    const size_t take = remaining < mode->rate ? remaining : mode->rate;
    for (size_t i = 0; i < take;) {
      const uint32_t share0 = mmio_region_read32(region, KMAC_STATE_REG_OFFSET + i);
      const uint32_t share1 = mmio_region_read32(
          region, KMAC_STATE_REG_OFFSET + KMAC_STATE_SIZE_BYTES / 2 + i);
      const uint32_t word = share0 ^ share1;
      for (size_t byte = 0; byte < sizeof(word) && i < take; ++byte) {
        digest[i++] = (uint8_t)(word >> (8 * byte));
      }
    }
    digest += take;
    remaining -= take;
    if (remaining != 0) {
      mmio_region_write32(region, KMAC_CMD_REG_OFFSET, KMAC_CMD_CMD_VALUE_RUN);
    }
  }
  mmio_region_write32(region, KMAC_CMD_REG_OFFSET, KMAC_CMD_CMD_VALUE_DONE);
  return wait_kmac(region, KMAC_STATUS_SHA3_IDLE_BIT);
}

HAL_StatusTypeDef HAL_KMAC_Hash(const KMAC_HandleTypeDef *kmac,
                                KMAC_AlgorithmTypeDef algorithm,
                                const uint8_t *message, size_t length,
                                uint8_t *digest, size_t digest_length) {
  if (kmac == NULL || kmac->Instance == 0 || (unsigned)algorithm >= HAL_KMAC_128 ||
      (message == NULL && length != 0) || digest == NULL || digest_length == 0) {
    return HAL_ERROR;
  }
  const KmacConfig *mode = &kModes[algorithm];
  if (mode->digest_length != 0 && digest_length != mode->digest_length) {
    return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(kmac->Instance);
  const HAL_StatusTypeDef status = wait_kmac(region, KMAC_STATUS_SHA3_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  configure_kmac(region, mode, false);
  return run_kmac(region, mode, false, message, length, digest, digest_length);
}

HAL_StatusTypeDef HAL_KMAC_Compute(
    const KMAC_HandleTypeDef *kmac, KMAC_AlgorithmTypeDef algorithm,
    const uint8_t *key_share0, const uint8_t *key_share1, size_t key_length,
    const uint8_t *custom, size_t custom_length,
    const uint8_t *message, size_t length, uint8_t *digest, size_t digest_length) {
  if (kmac == NULL || kmac->Instance == 0 ||
      (algorithm != HAL_KMAC_128 && algorithm != HAL_KMAC_256) || key_share0 == NULL ||
      (message == NULL && length != 0) || (custom == NULL && custom_length != 0) ||
      custom_length > HAL_KMAC_MAX_CUSTOM_BYTES || digest == NULL ||
      digest_length == 0 || digest_length > UINT32_MAX / 8) {
    return HAL_ERROR;
  }
  uint32_t key_size;
  switch (key_length) {
    case 16: key_size = KMAC_KEY_LEN_LEN_VALUE_KEY128; break;
    case 24: key_size = KMAC_KEY_LEN_LEN_VALUE_KEY192; break;
    case 32: key_size = KMAC_KEY_LEN_LEN_VALUE_KEY256; break;
    case 48: key_size = KMAC_KEY_LEN_LEN_VALUE_KEY384; break;
    case 64: key_size = KMAC_KEY_LEN_LEN_VALUE_KEY512; break;
    default: return HAL_ERROR;
  }
  const mmio_region_t region = mmio_region_from_addr(kmac->Instance);
  HAL_StatusTypeDef status = wait_kmac(region, KMAC_STATUS_SHA3_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  status = wait_kmac(region, KMAC_STATUS_ENTROPY_READY_BIT);
  if (status != HAL_OK) {
    return status;
  }
  const KmacConfig *mode = &kModes[algorithm];
  configure_kmac(region, mode, true);
  mmio_region_write32(region, KMAC_KEY_LEN_REG_OFFSET, key_size);
  load_key(region, key_share0, key_share1, key_length);
  load_prefix(region, custom, custom_length);

  status = run_kmac(region, mode, true, message, length, digest, digest_length);
  if (status == HAL_OK) {
    load_key(region, NULL, NULL, 0);
  }
  return status;
}
