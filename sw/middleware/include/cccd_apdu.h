#ifndef CCCD_APDU_H_
#define CCCD_APDU_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_csrng.h"
#include "cccd_hal_def.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CCCD_APDU_MAX_DATA (256u)

typedef struct {
  uint8_t cla;
  uint8_t ins;
  uint8_t p1;
  uint8_t p2;
  uint8_t lc;
  uint16_t le;
  bool has_lc;
  bool has_le;
  uint8_t data[CCCD_APDU_MAX_DATA];
} CCCD_APDU_Command;

typedef struct {
  uint8_t data[CCCD_APDU_MAX_DATA];
  size_t len;
  uint16_t sw;
} CCCD_APDU_Response;

typedef HAL_StatusTypeDef (*CCCD_Applet_WtxCallback)(void *ctx, uint8_t wtxm);
typedef HAL_StatusTypeDef (*CCCD_Applet_UidModeCallback)(void *ctx, bool uid_7byte);

typedef struct {
  bool selected;
  const CSRNG_HandleTypeDef *csrng;
  CCCD_Applet_WtxCallback wtx_cb;
  void *wtx_ctx;
  CCCD_Applet_UidModeCallback uid_mode_cb;
  void *uid_mode_ctx;
} CCCD_Applet_Context;

/* Parse ISO/IEC 7816-4 short APDU bytes (Cases 1, 2S, 3S, 4S). */
bool CCCD_APDU_Parse(const uint8_t *raw, size_t raw_len, CCCD_APDU_Command *cmd);

/* Serialize response payload followed by SW1, SW2. */
bool CCCD_APDU_Serialize(const CCCD_APDU_Response *rsp, uint8_t *out,
                         size_t max_out, size_t *out_len);

void CCCD_Applet_Init(CCCD_Applet_Context *ctx,
                      const CSRNG_HandleTypeDef *csrng,
                      CCCD_Applet_WtxCallback wtx_cb, void *wtx_ctx,
                      CCCD_Applet_UidModeCallback uid_mode_cb,
                      void *uid_mode_ctx);

void CCCD_Applet_ResetSession(CCCD_Applet_Context *ctx);

void CCCD_Applet_HandleCommand(CCCD_Applet_Context *ctx,
                               const CCCD_APDU_Command *cmd,
                               CCCD_APDU_Response *rsp);

/* Convenience callback matching ISO14443_TCL_ApduHandler signature. */
bool CCCD_Applet_HandleRaw(void *user_ctx, const uint8_t *raw_cmd,
                           size_t raw_cmd_len, uint8_t *raw_rsp,
                           size_t *raw_rsp_len, size_t max_raw_rsp_len);

#ifdef __cplusplus
}
#endif

#endif /* CCCD_APDU_H_ */
