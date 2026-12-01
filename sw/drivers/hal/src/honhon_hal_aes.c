#include "honhon_hal_aes.h"

#include "honhon.h"

enum { kDefaultAesTimeoutPolls = 1000000 };

static bool aes_handle_valid(const AES_HandleTypeDef *aes) {
  return aes != NULL && aes->Initialized;
}

static HAL_AES_StatusTypeDef map_dif_result(dif_result_t result) {
  switch (result) {
    case kDifOk:
      return HAL_AES_OK;
    case kDifUnavailable:
      return HAL_AES_BUSY;
    case kDifBadArg:
    case kDifLocked:
    case kDifIpFifoFull:
    case kDifOutOfRange:
    case kDifUnaligned:
      return HAL_AES_ERROR;
    case kDifError:
    default:
      return HAL_AES_ERROR;
  }
}

static HAL_AES_StatusTypeDef get_status(const AES_HandleTypeDef *aes,
                                        dif_aes_status_t flag, bool *set) {
  if (!aes_handle_valid(aes) || set == NULL) {
    return HAL_AES_ERROR;
  }
  return map_dif_result(dif_aes_get_status(&aes->Dif, flag, set));
}

static HAL_AES_StatusTypeDef check_alerts(AES_HandleTypeDef *aes) {
  bool fatal = false;
  bool recoverable = false;
  if (get_status(aes, kDifAesStatusAlertFatalFault, &fatal) != HAL_AES_OK ||
      get_status(aes, kDifAesStatusAlertRecovCtrlUpdateErr, &recoverable) !=
          HAL_AES_OK) {
    return HAL_AES_ERROR;
  }
  return fatal || recoverable ? HAL_AES_ALERT : HAL_AES_OK;
}

static HAL_AES_StatusTypeDef wait_for_flag(AES_HandleTypeDef *aes,
                                           dif_aes_status_t flag,
                                           bool expected) {
  for (uint32_t poll = 0; poll < aes->TimeoutPolls; ++poll) {
    HAL_AES_StatusTypeDef result = check_alerts(aes);
    if (result != HAL_AES_OK) {
      return result;
    }
    bool set = false;
    result = get_status(aes, flag, &set);
    if (result != HAL_AES_OK) {
      return result;
    }
    if (set == expected) {
      return HAL_AES_OK;
    }
  }
  return HAL_AES_TIMEOUT;
}

HAL_AES_StatusTypeDef HAL_AES_Init(AES_HandleTypeDef *aes) {
  if (aes == NULL || aes->Instance == 0) {
    return HAL_AES_ERROR;
  }
  if (aes->TimeoutPolls == 0) {
    aes->TimeoutPolls = kDefaultAesTimeoutPolls;
  }
  aes->Initialized = false;
  aes->TransactionActive = false;
  dif_result_t result =
      dif_aes_init(mmio_region_from_addr(aes->Instance), &aes->Dif);
  if (result != kDifOk) {
    return map_dif_result(result);
  }
  aes->Initialized = true;
  return HAL_AES_OK;
}

HAL_AES_StatusTypeDef HAL_AES_SetTimeout(AES_HandleTypeDef *aes,
                                         uint32_t timeout_polls) {
  if (aes == NULL || timeout_polls == 0) {
    return HAL_AES_ERROR;
  }
  aes->TimeoutPolls = timeout_polls;
  return HAL_AES_OK;
}

HAL_AES_StatusTypeDef HAL_AES_Reset(AES_HandleTypeDef *aes) {
  if (!aes_handle_valid(aes)) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusIdle, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  dif_result_t dif_result = dif_aes_reset(&aes->Dif);
  if (dif_result != kDifOk) {
    return map_dif_result(dif_result);
  }
  aes->TransactionActive = false;
  return HAL_AES_OK;
}

HAL_AES_StatusTypeDef HAL_AES_Start(
    AES_HandleTypeDef *aes, const dif_aes_transaction_t *transaction,
    const dif_aes_key_share_t *key, const dif_aes_iv_t *iv) {
  if (!aes_handle_valid(aes) || transaction == NULL ||
      aes->TransactionActive) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusIdle, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  dif_result_t dif_result = dif_aes_start(&aes->Dif, transaction, key, iv);
  if (dif_result != kDifOk) {
    return map_dif_result(dif_result);
  }
  aes->Transaction = *transaction;
  aes->TransactionActive = true;
  return HAL_AES_OK;
}

HAL_AES_StatusTypeDef HAL_AES_ProcessBlock(AES_HandleTypeDef *aes,
                                           const dif_aes_data_t *input,
                                           dif_aes_data_t *output) {
  if (!aes_handle_valid(aes) || !aes->TransactionActive || input == NULL ||
      output == NULL) {
    return HAL_AES_ERROR;
  }

  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusInputReady, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  dif_result_t dif_result = dif_aes_load_data(&aes->Dif, *input);
  if (dif_result != kDifOk) {
    return map_dif_result(dif_result);
  }

  if (aes->Transaction.manual_operation == kDifAesManualOperationManual) {
    dif_result = dif_aes_trigger(&aes->Dif, kDifAesTriggerStart);
    if (dif_result != kDifOk) {
      return map_dif_result(dif_result);
    }
  }

  result = wait_for_flag(aes, kDifAesStatusOutputValid, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  return map_dif_result(dif_aes_read_output(&aes->Dif, output));
}

HAL_AES_StatusTypeDef HAL_AES_ProcessBlocks(AES_HandleTypeDef *aes,
                                           const dif_aes_data_t *input,
                                           dif_aes_data_t *output,
                                           size_t block_count) {
  if (input == NULL || output == NULL || block_count == 0) {
    return HAL_AES_ERROR;
  }
  for (size_t i = 0; i < block_count; ++i) {
    HAL_AES_StatusTypeDef result =
        HAL_AES_ProcessBlock(aes, &input[i], &output[i]);
    if (result != HAL_AES_OK) {
      return result;
    }
  }
  return HAL_AES_OK;
}

HAL_AES_StatusTypeDef HAL_AES_End(AES_HandleTypeDef *aes) {
  if (!aes_handle_valid(aes) || !aes->TransactionActive) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result = wait_for_flag(aes, kDifAesStatusIdle, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  dif_result_t dif_result = dif_aes_end(&aes->Dif);
  if (dif_result != kDifOk) {
    return map_dif_result(dif_result);
  }
  aes->TransactionActive = false;
  return HAL_AES_OK;
}

HAL_AES_StatusTypeDef HAL_AES_GetStatus(AES_HandleTypeDef *aes,
                                        dif_aes_status_t flag, bool *set) {
  return get_status(aes, flag, set);
}

HAL_AES_StatusTypeDef HAL_AES_Trigger(AES_HandleTypeDef *aes,
                                      dif_aes_trigger_t trigger) {
  if (!aes_handle_valid(aes)) {
    return HAL_AES_ERROR;
  }
  return map_dif_result(dif_aes_trigger(&aes->Dif, trigger));
}

HAL_AES_StatusTypeDef HAL_AES_SetGcmPhase(AES_HandleTypeDef *aes,
                                          uint32_t phase,
                                          size_t valid_bytes) {
  if (!aes_handle_valid(aes) || !aes->TransactionActive ||
      aes->Transaction.mode != kDifAesModeGcm || valid_bytes > 16) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusIdle, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  return map_dif_result(
      dif_aes_set_gcm_phase(&aes->Dif, phase, valid_bytes));
}

HAL_AES_StatusTypeDef HAL_AES_LoadGcmTagLength(AES_HandleTypeDef *aes,
                                               uint64_t plaintext_bits,
                                               uint64_t aad_bits) {
  if (!aes_handle_valid(aes) || !aes->TransactionActive ||
      aes->Transaction.mode != kDifAesModeGcm) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusInputReady, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  return map_dif_result(
      dif_aes_load_gcm_tag_len(&aes->Dif, plaintext_bits, aad_bits));
}

HAL_AES_StatusTypeDef HAL_AES_ReadIv(AES_HandleTypeDef *aes,
                                     dif_aes_iv_t *iv) {
  if (!aes_handle_valid(aes) || iv == NULL) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusIdle, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  return map_dif_result(dif_aes_read_iv(&aes->Dif, iv));
}

HAL_AES_StatusTypeDef HAL_AES_LoadIv(AES_HandleTypeDef *aes,
                                     const dif_aes_iv_t *iv) {
  if (!aes_handle_valid(aes) || iv == NULL) {
    return HAL_AES_ERROR;
  }
  HAL_AES_StatusTypeDef result =
      wait_for_flag(aes, kDifAesStatusIdle, true);
  if (result != HAL_AES_OK) {
    return result;
  }
  return map_dif_result(dif_aes_load_iv(&aes->Dif, *iv));
}
