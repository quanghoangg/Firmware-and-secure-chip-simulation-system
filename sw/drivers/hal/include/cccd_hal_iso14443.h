#ifndef CCCD_HAL_ISO14443_H_
#define CCCD_HAL_ISO14443_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  uint16_t Atqa;
  uint8_t Sak;
  uint8_t Uid[7];
  uint8_t UidLen; /* 4 (single-cascade) or 7 (double-cascade) */
  bool AutoAnticoll;
  bool AutoCrcTx;
} ISO14443_ConfigTypeDef;

typedef struct {
  uintptr_t Instance;
} ISO14443_HandleTypeDef;

HAL_StatusTypeDef HAL_ISO14443_Init(const ISO14443_HandleTypeDef *handle,
                                    const ISO14443_ConfigTypeDef *config);
HAL_StatusTypeDef HAL_ISO14443_ConfigureUid(const ISO14443_HandleTypeDef *handle,
                                            uint16_t atqa, uint8_t sak,
                                            const uint8_t *uid, uint8_t uid_len);

bool HAL_ISO14443_IsFieldOn(const ISO14443_HandleTypeDef *handle);
bool HAL_ISO14443_IsActive(const ISO14443_HandleTypeDef *handle);
uint8_t HAL_ISO14443_GetState(const ISO14443_HandleTypeDef *handle);
bool HAL_ISO14443_HasRxFrame(const ISO14443_HandleTypeDef *handle);
uint32_t HAL_ISO14443_GetFdtCycles(const ISO14443_HandleTypeDef *handle);
HAL_StatusTypeDef HAL_ISO14443_GoHalt(const ISO14443_HandleTypeDef *handle);

HAL_StatusTypeDef HAL_ISO14443_RecvFrame(const ISO14443_HandleTypeDef *handle,
                                         uint8_t *buf, size_t max_len,
                                         size_t *out_len, bool *crc_ok,
                                         bool *parity_err);
HAL_StatusTypeDef HAL_ISO14443_SendFrame(const ISO14443_HandleTypeDef *handle,
                                         const uint8_t *buf, size_t len,
                                         bool halt_after_tx);

#ifdef __cplusplus
}
#endif

#endif /* CCCD_HAL_ISO14443_H_ */
