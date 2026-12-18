#ifndef CCCD_ISO14443_TCL_H_
#define CCCD_ISO14443_TCL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_iso14443.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ISO14443_TCL_MAX_APDU_SIZE  (264u)
#define ISO14443_TCL_MAX_FRAME_SIZE (64u)
#define ISO14443_TCL_FSCI           (2u)
#define ISO14443_TCL_FSC            (32u)

typedef bool (*ISO14443_TCL_ApduHandler)(void *user_ctx,
                                         const uint8_t *cmd, size_t cmd_len,
                                         uint8_t *rsp, size_t *rsp_len,
                                         size_t max_rsp_len);

typedef void (*ISO14443_TCL_SessionResetHandler)(void *user_ctx);

typedef struct {
  const ISO14443_HandleTypeDef *hal;
  ISO14443_TCL_ApduHandler apdu_handler;
  ISO14443_TCL_SessionResetHandler reset_handler;
  void *user_ctx;

  bool was_active;
  bool activated;
  bool pps_allowed;
  uint8_t cid;
  uint8_t picc_bn;
  uint16_t max_frame_size;

  bool rx_chaining;
  uint8_t rx_apdu[ISO14443_TCL_MAX_APDU_SIZE];
  size_t rx_apdu_len;

  bool tx_chaining;
  uint8_t tx_apdu[ISO14443_TCL_MAX_APDU_SIZE];
  size_t tx_apdu_len;
  size_t tx_apdu_offset;

  bool has_last_tx;
  uint8_t last_tx[ISO14443_TCL_MAX_FRAME_SIZE];
  size_t last_tx_len;
} ISO14443_TCL_Context;

void ISO14443_TCL_Init(ISO14443_TCL_Context *ctx,
                       const ISO14443_HandleTypeDef *hal,
                       ISO14443_TCL_ApduHandler apdu_handler,
                       ISO14443_TCL_SessionResetHandler reset_handler,
                       void *user_ctx);

void ISO14443_TCL_Reset(ISO14443_TCL_Context *ctx);

/* Non-blocking poll: call repeatedly from the main loop. */
HAL_StatusTypeDef ISO14443_TCL_Poll(ISO14443_TCL_Context *ctx);

/* Request extra frame waiting time (S(WTX)) while executing a slow APDU. */
HAL_StatusTypeDef ISO14443_TCL_SendWTX(ISO14443_TCL_Context *ctx, uint8_t wtxm);

#ifdef __cplusplus
}
#endif

#endif /* CCCD_ISO14443_TCL_H_ */
