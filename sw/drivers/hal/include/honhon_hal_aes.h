#ifndef HONHON_HAL_AES_H_
#define HONHON_HAL_AES_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sw/device/lib/dif/dif_aes.h"

typedef enum {
  HAL_AES_OK = 0,
  HAL_AES_ERROR,
  HAL_AES_BUSY,
  HAL_AES_TIMEOUT,
  HAL_AES_ALERT,
} HAL_AES_StatusTypeDef;

/**
 * AES handle for honhon. `TimeoutPolls` bounds waits performed by this HAL;
 * it is a polling-iteration limit, not a wall-clock duration.
 */
typedef struct {
  uintptr_t Instance;
  uint32_t TimeoutPolls;
  dif_aes_t Dif;
  dif_aes_transaction_t Transaction;
  bool Initialized;
  bool TransactionActive;
} AES_HandleTypeDef;

/** Initialize a handle for the AES MMIO block. */
HAL_AES_StatusTypeDef HAL_AES_Init(AES_HandleTypeDef *aes);

/** Set the bounded polling limit. Zero is rejected. */
HAL_AES_StatusTypeDef HAL_AES_SetTimeout(AES_HandleTypeDef *aes,
                                         uint32_t timeout_polls);

/** Reset the AES IP and clear the current transaction state. */
HAL_AES_StatusTypeDef HAL_AES_Reset(AES_HandleTypeDef *aes);

/** Start one AES message/transaction using the OpenTitan DIF configuration. */
HAL_AES_StatusTypeDef HAL_AES_Start(
    AES_HandleTypeDef *aes, const dif_aes_transaction_t *transaction,
    const dif_aes_key_share_t *key, const dif_aes_iv_t *iv);

/**
 * Process one 128-bit block. Waits for input-ready and output-valid, observing
 * the transaction's automatic/manual operation setting.
 */
HAL_AES_StatusTypeDef HAL_AES_ProcessBlock(AES_HandleTypeDef *aes,
                                           const dif_aes_data_t *input,
                                           dif_aes_data_t *output);

/** Process `block_count` consecutive 128-bit blocks. */
HAL_AES_StatusTypeDef HAL_AES_ProcessBlocks(AES_HandleTypeDef *aes,
                                           const dif_aes_data_t *input,
                                           dif_aes_data_t *output,
                                           size_t block_count);

/** Finish the message and securely clear AES state through the DIF. */
HAL_AES_StatusTypeDef HAL_AES_End(AES_HandleTypeDef *aes);

/** Query a DIF status flag. */
HAL_AES_StatusTypeDef HAL_AES_GetStatus(AES_HandleTypeDef *aes,
                                        dif_aes_status_t flag, bool *set);

/** Issue one AES trigger (clear, reseed, or manual start). */
HAL_AES_StatusTypeDef HAL_AES_Trigger(AES_HandleTypeDef *aes,
                                      dif_aes_trigger_t trigger);

/** GCM helpers; call only while a GCM transaction is active. */
HAL_AES_StatusTypeDef HAL_AES_SetGcmPhase(AES_HandleTypeDef *aes,
                                          uint32_t phase,
                                          size_t valid_bytes);
HAL_AES_StatusTypeDef HAL_AES_LoadGcmTagLength(AES_HandleTypeDef *aes,
                                               uint64_t plaintext_bits,
                                               uint64_t aad_bits);

/** Read or replace the IV while the AES unit is idle. */
HAL_AES_StatusTypeDef HAL_AES_ReadIv(AES_HandleTypeDef *aes,
                                     dif_aes_iv_t *iv);
HAL_AES_StatusTypeDef HAL_AES_LoadIv(AES_HandleTypeDef *aes,
                                     const dif_aes_iv_t *iv);

#endif  // HONHON_HAL_AES_H_
