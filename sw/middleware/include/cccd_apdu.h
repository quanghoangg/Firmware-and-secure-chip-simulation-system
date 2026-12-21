#ifndef CCCD_APDU_H_
#define CCCD_APDU_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_hal_def.h"
#include "cccd_hal_rng.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CCCD_APDU_MAX_DATA (256u)

/* CCCD demo applet instruction and framing constants shared across transports. */
enum {
  CCCD_APDU_CLA_ISO = 0x00u,
  CCCD_APDU_CLA_PROPRIETARY = 0x80u,

  CCCD_APDU_INS_SELECT = 0xA4u,
  CCCD_APDU_INS_GET_CHALLENGE = 0x84u,
  CCCD_APDU_INS_GET_VERSION = 0xCAu,
  CCCD_APDU_INS_ECHO = 0xE0u,
  CCCD_APDU_INS_WTX_TEST = 0xF0u,
  CCCD_APDU_INS_CONFIG_UID = 0xF2u,

  CCCD_APDU_SELECT_P1 = 0x04u,
  CCCD_APDU_SELECT_P2 = 0x0Cu,
  CCCD_APDU_AID_LEN = 6u,
  CCCD_APDU_MAX_CHALLENGE_LEN = 32u,
  CCCD_APDU_MAX_ECHO_LEN = 160u,
};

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
  const RNG_HandleTypeDef *rng;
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
                      const RNG_HandleTypeDef *rng,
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
