#include "cccd_hal_kmac.h"

#include "cccd_hal_internal.h"

typedef struct {
  uint32_t mode;
  uint32_t strength;
  size_t rate;
  size_t digest_length;
} KmacConfig;

static const KmacConfig kModes[] = {
    [HAL_KMAC_SHA3_224] = {KMAC_CFG_SHADOWED_MODE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_L224, 144, 28},
    [HAL_KMAC_SHA3_256] = {KMAC_CFG_SHADOWED_MODE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_L256, 136, 32},
    [HAL_KMAC_SHA3_384] = {KMAC_CFG_SHADOWED_MODE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_L384, 104, 48},
    [HAL_KMAC_SHA3_512] = {KMAC_CFG_SHADOWED_MODE_SHA3,
                           KMAC_CFG_SHADOWED_KSTRENGTH_L512, 72, 64},
    [HAL_KMAC_SHAKE128] = {KMAC_CFG_SHADOWED_MODE_SHAKE,
                           KMAC_CFG_SHADOWED_KSTRENGTH_L128, 168, 0},
    [HAL_KMAC_SHAKE256] = {KMAC_CFG_SHADOWED_MODE_SHAKE,
                           KMAC_CFG_SHADOWED_KSTRENGTH_L256, 136, 0},
    [HAL_KMAC_128] = {KMAC_CFG_SHADOWED_MODE_CSHAKE,
                      KMAC_CFG_SHADOWED_KSTRENGTH_L128, 168, 0},
    [HAL_KMAC_256] = {KMAC_CFG_SHADOWED_MODE_CSHAKE,
                      KMAC_CFG_SHADOWED_KSTRENGTH_L256, 136, 0},
};

static HAL_StatusTypeDef wait_kmac(const KMAC_TypeDef *regs, unsigned bit) {
  const uint32_t alerts = CCCD_BIT(KMAC_STATUS_ALERT_FATAL_FAULT_BIT) |
                          CCCD_BIT(KMAC_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT);
  const uint32_t error = CCCD_BIT(KMAC_INTR_KMAC_ERR_BIT);
  const uint32_t target = CCCD_BIT(bit);
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = regs->STATUS;
    if ((status & alerts) != 0u || (regs->INTR_STATE & error) != 0u) {
      return HAL_ERROR;
    }
    if ((status & target) != 0u) {
      return HAL_OK;
    }
  }
  return HAL_TIMEOUT;
}

HAL_StatusTypeDef HAL_KMAC_Init(const KMAC_HandleTypeDef *kmac) {
  if (kmac == NULL || kmac->Instance == 0) {
    return HAL_ERROR;
  }
  KMAC_TypeDef *const regs = (KMAC_TypeDef *)kmac->Instance;
  const HAL_StatusTypeDef status = wait_kmac(regs, KMAC_STATUS_SHA3_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  // EDN mode (zero), boot entropy disabled, refresh after each keyed operation.
  const uint32_t config = CCCD_FIELD_PREP(
      KMAC_ENTROPY_CFG_SHADOWED_REFRESH_THRESHOLD_MASK,
      KMAC_ENTROPY_CFG_SHADOWED_REFRESH_THRESHOLD_SHIFT, 1u);
  cccd_write_shadowed(&regs->ENTROPY_CFG_SHADOWED, config);
  return wait_kmac(regs, KMAC_STATUS_ENTROPY_READY_BIT);
}

static void configure_kmac(KMAC_TypeDef *regs, const KmacConfig *mode, bool keyed) {
  uint32_t config = CCCD_FIELD_SET(KMAC_CFG_SHADOWED_RESVAL,
                                   KMAC_CFG_SHADOWED_MODE_MASK,
                                   KMAC_CFG_SHADOWED_MODE_SHIFT, mode->mode);
  config = CCCD_FIELD_SET(config, KMAC_CFG_SHADOWED_KSTRENGTH_MASK,
                          KMAC_CFG_SHADOWED_KSTRENGTH_SHIFT, mode->strength);
  if (keyed) {
    config |= CCCD_BIT(KMAC_CFG_SHADOWED_KMAC_EN_BIT);
  }
  cccd_write_shadowed(&regs->CFG_SHADOWED, config);
}

static void load_key(KMAC_TypeDef *regs, const uint8_t *key_share0,
                     const uint8_t *key_share1, size_t key_length) {
  for (size_t word = 0; word < KMAC_PARAM_NUM_WORDS_KEY; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    regs->KEY_SHARE0[word] =
        offset < key_length ? hal_load_le32(key_share0 + offset) : 0u;
  }
  for (size_t word = 0; word < KMAC_PARAM_NUM_WORDS_KEY; ++word) {
    const size_t offset = word * sizeof(uint32_t);
    regs->KEY_SHARE1[word] =
        key_share1 != NULL && offset < key_length ? hal_load_le32(key_share1 + offset) : 0u;
  }
}

static void load_prefix(KMAC_TypeDef *regs, const uint8_t *custom, size_t length) {
  uint8_t prefix[KMAC_PARAM_NUM_WORDS_PREFIX * sizeof(uint32_t)];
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
  for (size_t word = 0; word < KMAC_PARAM_NUM_WORDS_PREFIX; ++word) {
    regs->PREFIX[word] = hal_load_le32(prefix + word * sizeof(uint32_t));
  }
}

static void write_output_length(KMAC_TypeDef *regs, uint32_t bits) {
  unsigned bytes = 1;
  for (uint32_t remaining = bits >> 8; remaining != 0u; remaining >>= 8) {
    ++bytes;
  }
  // SP 800-185 right_encode(output length in bits).
  for (unsigned i = bytes; i > 0; --i) {
    regs->MSG_FIFO_BYTE[0] = (uint8_t)(bits >> (8 * (i - 1)));
  }
  regs->MSG_FIFO_BYTE[0] = (uint8_t)bytes;
}

static HAL_StatusTypeDef run_kmac(KMAC_TypeDef *regs, const KmacConfig *mode,
                                  bool keyed, const uint8_t *message, size_t length,
                                  uint8_t *digest, size_t digest_length) {
  regs->INTR_STATE = CCCD_BIT(KMAC_INTR_KMAC_DONE_BIT);
  regs->CMD = KMAC_CMD_VALUE_START;
  for (size_t i = 0; i < length; ++i) {
    regs->MSG_FIFO_BYTE[0] = message[i];
  }
  if (keyed) {
    write_output_length(regs, (uint32_t)(digest_length * 8));
  }
  regs->CMD = KMAC_CMD_VALUE_PROCESS;

  for (size_t remaining = digest_length; remaining != 0;) {
    const HAL_StatusTypeDef status = wait_kmac(regs, KMAC_STATUS_SHA3_SQUEEZE_BIT);
    if (status != HAL_OK) {
      return status;
    }
    const size_t take = remaining < mode->rate ? remaining : mode->rate;
    for (size_t i = 0; i < take;) {
      const size_t word_idx = i / sizeof(uint32_t);
      const uint32_t share0 = regs->STATE[word_idx];
      const uint32_t share1 = regs->STATE[KMAC_STATE_SHARE_WORDS + word_idx];
      const uint32_t word = share0 ^ share1;
      for (size_t byte = 0; byte < sizeof(word) && i < take; ++byte) {
        digest[i++] = (uint8_t)(word >> (8 * byte));
      }
    }
    digest += take;
    remaining -= take;
    if (remaining != 0) {
      regs->CMD = KMAC_CMD_VALUE_RUN;
    }
  }
  regs->CMD = KMAC_CMD_VALUE_DONE;
  return wait_kmac(regs, KMAC_STATUS_SHA3_IDLE_BIT);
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
  KMAC_TypeDef *const regs = (KMAC_TypeDef *)kmac->Instance;
  const HAL_StatusTypeDef status = wait_kmac(regs, KMAC_STATUS_SHA3_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  configure_kmac(regs, mode, false);
  return run_kmac(regs, mode, false, message, length, digest, digest_length);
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
    case 16: key_size = KMAC_KEY_LEN_KEY128; break;
    case 24: key_size = KMAC_KEY_LEN_KEY192; break;
    case 32: key_size = KMAC_KEY_LEN_KEY256; break;
    case 48: key_size = KMAC_KEY_LEN_KEY384; break;
    case 64: key_size = KMAC_KEY_LEN_KEY512; break;
    default: return HAL_ERROR;
  }
  KMAC_TypeDef *const regs = (KMAC_TypeDef *)kmac->Instance;
  HAL_StatusTypeDef status = wait_kmac(regs, KMAC_STATUS_SHA3_IDLE_BIT);
  if (status != HAL_OK) {
    return status;
  }
  status = wait_kmac(regs, KMAC_STATUS_ENTROPY_READY_BIT);
  if (status != HAL_OK) {
    return status;
  }
  const KmacConfig *mode = &kModes[algorithm];
  configure_kmac(regs, mode, true);
  regs->KEY_LEN = key_size;
  load_key(regs, key_share0, key_share1, key_length);
  load_prefix(regs, custom, custom_length);

  status = run_kmac(regs, mode, true, message, length, digest, digest_length);
  if (status == HAL_OK) {
    load_key(regs, NULL, NULL, 0);
  }
  return status;
}
