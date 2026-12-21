#include "cccd_apdu.h"

static const uint8_t kDemoAid[] = {0xF0u, 0x43u, 0x43u, 0x43u, 0x44u, 0x01u};
_Static_assert(sizeof(kDemoAid) == CCCD_APDU_AID_LEN,
               "Demo AID length must match CCCD_APDU_AID_LEN");

enum {
  kDemoVersion = 0x01u,
  kWtxWorkIters = 1000u,
  kWtxTestMultiplier = 2u,

  /* ISO/IEC 7816-4 status words. */
  kSwOk = 0x9000u,
  kSwWrongLength = 0x6700u,
  kSwConditionsNotSatisfied = 0x6985u,
  kSwFileNotFound = 0x6A82u,
  kSwWrongP1P2 = 0x6A86u,
  kSwWrongLeBase = 0x6C00u,
  kSwInsNotSupported = 0x6D00u,
  kSwClaNotSupported = 0x6E00u,
  kSwInternalError = 0x6F00u,
};

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t len) {
  for (size_t i = 0u; i < len; ++i) {
    dst[i] = src[i];
  }
}

static uint16_t decode_short_le(uint8_t le_byte) {
  return (le_byte == 0u) ? 256u : (uint16_t)le_byte;
}

static bool check_selected_zero_params(const CCCD_Applet_Context *ctx,
                                       const CCCD_APDU_Command *cmd,
                                       CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || cmd->p2 != 0x00u) {
    rsp->sw = kSwWrongP1P2;
    return false;
  }
  if (!ctx->selected) {
    rsp->sw = kSwConditionsNotSatisfied;
    return false;
  }
  return true;
}

bool CCCD_APDU_Parse(const uint8_t *raw, size_t raw_len, CCCD_APDU_Command *cmd) {
  if (raw == NULL || cmd == NULL || raw_len < 4u) {
    return false;
  }

  cmd->cla = raw[0];
  cmd->ins = raw[1];
  cmd->p1 = raw[2];
  cmd->p2 = raw[3];
  cmd->lc = 0u;
  cmd->le = 0u;
  cmd->has_lc = false;
  cmd->has_le = false;

  if (raw_len == 4u) {
    /* Case 1: no command data, no response data expected. */
    return true;
  }
  if (raw_len == 5u) {
    /* Case 2S: no command data, short Le. */
    cmd->has_le = true;
    cmd->le = decode_short_le(raw[4]);
    return true;
  }

  /* Case 3S / 4S: raw[4] is non-zero short Lc. */
  const uint8_t lc = raw[4];
  const size_t case3_len = 5u + (size_t)lc;
  if (lc == 0u || (raw_len != case3_len && raw_len != case3_len + 1u)) {
    return false;
  }

  cmd->has_lc = true;
  cmd->lc = lc;
  copy_bytes(cmd->data, &raw[5], lc);
  if (raw_len == case3_len + 1u) {
    cmd->has_le = true;
    cmd->le = decode_short_le(raw[case3_len]);
  }
  return true;
}

bool CCCD_APDU_Serialize(const CCCD_APDU_Response *rsp, uint8_t *out,
                         size_t max_out, size_t *out_len) {
  if (rsp == NULL || out == NULL || out_len == NULL) {
    return false;
  }
  if (rsp->len > sizeof(rsp->data) || rsp->len + 2u > max_out) {
    return false;
  }

  copy_bytes(out, rsp->data, rsp->len);
  out[rsp->len] = (uint8_t)(rsp->sw >> 8);
  out[rsp->len + 1u] = (uint8_t)(rsp->sw & 0xFFu);
  *out_len = rsp->len + 2u;
  return true;
}

void CCCD_Applet_Init(CCCD_Applet_Context *ctx,
                      const RNG_HandleTypeDef *rng,
                      CCCD_Applet_WtxCallback wtx_cb, void *wtx_ctx,
                      CCCD_Applet_UidModeCallback uid_mode_cb,
                      void *uid_mode_ctx) {
  if (ctx == NULL) {
    return;
  }
  ctx->selected = false;
  ctx->rng = rng;
  ctx->wtx_cb = wtx_cb;
  ctx->wtx_ctx = wtx_ctx;
  ctx->uid_mode_cb = uid_mode_cb;
  ctx->uid_mode_ctx = uid_mode_ctx;
}

void CCCD_Applet_ResetSession(CCCD_Applet_Context *ctx) {
  if (ctx != NULL) {
    ctx->selected = false;
  }
}

static void handle_select(CCCD_Applet_Context *ctx, const CCCD_APDU_Command *cmd,
                          CCCD_APDU_Response *rsp) {
  if (cmd->p1 != CCCD_APDU_SELECT_P1 || cmd->p2 != CCCD_APDU_SELECT_P2) {
    rsp->sw = kSwWrongP1P2;
    return;
  }
  if (!cmd->has_lc || cmd->lc != sizeof(kDemoAid)) {
    rsp->sw = kSwWrongLength;
    return;
  }

  unsigned diff = 0u;
  for (size_t i = 0u; i < sizeof(kDemoAid); ++i) {
    diff |= (unsigned)(cmd->data[i] ^ kDemoAid[i]);
  }
  if (diff == 0u) {
    ctx->selected = true;
    rsp->sw = kSwOk;
  } else {
    rsp->sw = kSwFileNotFound;
  }
}

static void handle_get_version(const CCCD_Applet_Context *ctx,
                               const CCCD_APDU_Command *cmd,
                               CCCD_APDU_Response *rsp) {
  if (!check_selected_zero_params(ctx, cmd, rsp)) {
    return;
  }
  if (cmd->has_lc) {
    rsp->sw = kSwWrongLength;
    return;
  }
  if (!cmd->has_le || cmd->le != 1u) {
    rsp->sw = (uint16_t)(kSwWrongLeBase | 1u);
    return;
  }

  rsp->data[0] = kDemoVersion;
  rsp->len = 1u;
  rsp->sw = kSwOk;
}

static void handle_get_challenge(const CCCD_Applet_Context *ctx,
                                 const CCCD_APDU_Command *cmd,
                                 CCCD_APDU_Response *rsp) {
  if (!check_selected_zero_params(ctx, cmd, rsp)) {
    return;
  }
  if (cmd->has_lc || !cmd->has_le || cmd->le == 0u ||
      cmd->le > CCCD_APDU_MAX_CHALLENGE_LEN) {
    rsp->sw = kSwWrongLength;
    return;
  }
  if (ctx->rng == NULL ||
      HAL_RNG_GenerateBytes(ctx->rng, rsp->data, (size_t)cmd->le) != HAL_OK) {
    rsp->sw = kSwInternalError;
    return;
  }

  rsp->len = (size_t)cmd->le;
  rsp->sw = kSwOk;
}

static void handle_echo_chain(const CCCD_Applet_Context *ctx,
                              const CCCD_APDU_Command *cmd,
                              CCCD_APDU_Response *rsp) {
  if (!check_selected_zero_params(ctx, cmd, rsp)) {
    return;
  }
  if (!cmd->has_lc || cmd->lc == 0u || cmd->lc > CCCD_APDU_MAX_ECHO_LEN) {
    rsp->sw = kSwWrongLength;
    return;
  }
  if (cmd->has_le && cmd->le < (uint16_t)cmd->lc) {
    rsp->sw = (uint16_t)(kSwWrongLeBase | cmd->lc);
    return;
  }

  copy_bytes(rsp->data, cmd->data, cmd->lc);
  rsp->len = cmd->lc;
  rsp->sw = kSwOk;
}

static void handle_wtx_test(const CCCD_Applet_Context *ctx,
                            const CCCD_APDU_Command *cmd,
                            CCCD_APDU_Response *rsp) {
  if (!check_selected_zero_params(ctx, cmd, rsp)) {
    return;
  }
  if (cmd->has_lc) {
    rsp->sw = kSwWrongLength;
    return;
  }
  if (cmd->has_le && cmd->le != 2u) {
    rsp->sw = (uint16_t)(kSwWrongLeBase | 2u);
    return;
  }

  if (ctx->wtx_cb != NULL) {
    if (ctx->wtx_cb(ctx->wtx_ctx, kWtxTestMultiplier) != HAL_OK) {
      rsp->sw = kSwInternalError;
      return;
    }
    for (volatile uint32_t i = 0u; i < kWtxWorkIters; ++i) {
    }
  }

  rsp->data[0] = (uint8_t)'O';
  rsp->data[1] = (uint8_t)'K';
  rsp->len = 2u;
  rsp->sw = kSwOk;
}

static void handle_config_uid(const CCCD_Applet_Context *ctx,
                              const CCCD_APDU_Command *cmd,
                              CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || (cmd->p2 != 0x00u && cmd->p2 != 0x01u)) {
    rsp->sw = kSwWrongP1P2;
    return;
  }
  if (cmd->has_lc) {
    rsp->sw = kSwWrongLength;
    return;
  }
  if (ctx->uid_mode_cb != NULL) {
    if (ctx->uid_mode_cb(ctx->uid_mode_ctx, cmd->p2 == 0x01u) != HAL_OK) {
      rsp->sw = kSwInternalError;
      return;
    }
  }
  rsp->sw = kSwOk;
}

void CCCD_Applet_HandleCommand(CCCD_Applet_Context *ctx,
                               const CCCD_APDU_Command *cmd,
                               CCCD_APDU_Response *rsp) {
  if (rsp == NULL) {
    return;
  }
  rsp->len = 0u;
  rsp->sw = kSwInternalError;

  if (ctx == NULL || cmd == NULL) {
    return;
  }

  switch (((uint16_t)cmd->cla << 8) | cmd->ins) {
    case (CCCD_APDU_CLA_ISO << 8) | CCCD_APDU_INS_SELECT:
      handle_select(ctx, cmd, rsp);
      break;
    case (CCCD_APDU_CLA_PROPRIETARY << 8) | CCCD_APDU_INS_GET_VERSION:
      handle_get_version(ctx, cmd, rsp);
      break;
    case (CCCD_APDU_CLA_ISO << 8) | CCCD_APDU_INS_GET_CHALLENGE:
      handle_get_challenge(ctx, cmd, rsp);
      break;
    case (CCCD_APDU_CLA_PROPRIETARY << 8) | CCCD_APDU_INS_ECHO:
      handle_echo_chain(ctx, cmd, rsp);
      break;
    case (CCCD_APDU_CLA_PROPRIETARY << 8) | CCCD_APDU_INS_WTX_TEST:
      handle_wtx_test(ctx, cmd, rsp);
      break;
    case (CCCD_APDU_CLA_PROPRIETARY << 8) | CCCD_APDU_INS_CONFIG_UID:
      handle_config_uid(ctx, cmd, rsp);
      break;
    default:
      if (cmd->cla == CCCD_APDU_CLA_ISO || cmd->cla == CCCD_APDU_CLA_PROPRIETARY) {
        rsp->sw = kSwInsNotSupported;
      } else {
        rsp->sw = kSwClaNotSupported;
      }
      break;
  }
}

bool CCCD_Applet_HandleRaw(void *user_ctx, const uint8_t *raw_cmd,
                           size_t raw_cmd_len, uint8_t *raw_rsp,
                           size_t *raw_rsp_len, size_t max_raw_rsp_len) {
  CCCD_Applet_Context *const ctx = (CCCD_Applet_Context *)user_ctx;
  CCCD_APDU_Command cmd;
  CCCD_APDU_Response rsp;
  rsp.len = 0u;

  if (!CCCD_APDU_Parse(raw_cmd, raw_cmd_len, &cmd)) {
    rsp.sw = kSwWrongLength;
  } else {
    CCCD_Applet_HandleCommand(ctx, &cmd, &rsp);
  }
  return CCCD_APDU_Serialize(&rsp, raw_rsp, max_raw_rsp_len, raw_rsp_len);
}
