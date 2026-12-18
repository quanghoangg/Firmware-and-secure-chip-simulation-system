#include "cccd_apdu.h"

static const uint8_t kDemoAid[] = {0xF0u, 0x43u, 0x43u, 0x43u, 0x44u, 0x01u};

enum {
  kDemoVersion = 0x01u,
  kMaxChallengeLen = 32u,
  kMaxEchoLen = 160u,
  kWtxWorkIters = 1000u,
};

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t len) {
  for (size_t i = 0u; i < len; ++i) {
    dst[i] = src[i];
  }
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
    cmd->le = (raw[4] == 0u) ? 256u : (uint16_t)raw[4];
    return true;
  }

  /* Case 3S / 4S: raw[4] is non-zero short Lc. */
  const uint8_t lc = raw[4];
  if (lc == 0u) {
    return false;
  }
  if (raw_len == (size_t)5u + (size_t)lc) {
    cmd->has_lc = true;
    cmd->lc = lc;
    copy_bytes(cmd->data, &raw[5], lc);
    return true;
  }
  if (raw_len == (size_t)6u + (size_t)lc) {
    cmd->has_lc = true;
    cmd->lc = lc;
    copy_bytes(cmd->data, &raw[5], lc);
    const uint8_t le_byte = raw[5u + lc];
    cmd->has_le = true;
    cmd->le = (le_byte == 0u) ? 256u : (uint16_t)le_byte;
    return true;
  }

  return false;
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
                      const CSRNG_HandleTypeDef *csrng,
                      CCCD_Applet_WtxCallback wtx_cb, void *wtx_ctx,
                      CCCD_Applet_UidModeCallback uid_mode_cb,
                      void *uid_mode_ctx) {
  if (ctx == NULL) {
    return;
  }
  ctx->selected = false;
  ctx->csrng = csrng;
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
  if (cmd->p1 != 0x04u || cmd->p2 != 0x0Cu) {
    rsp->sw = 0x6A86u;
    return;
  }
  if (!cmd->has_lc || cmd->lc != sizeof(kDemoAid)) {
    rsp->sw = 0x6700u;
    return;
  }

  unsigned diff = 0u;
  for (size_t i = 0u; i < sizeof(kDemoAid); ++i) {
    diff |= (unsigned)(cmd->data[i] ^ kDemoAid[i]);
  }
  if (diff == 0u) {
    ctx->selected = true;
    rsp->sw = 0x9000u;
  } else {
    rsp->sw = 0x6A82u;
  }
}

static void handle_get_version(const CCCD_Applet_Context *ctx,
                               const CCCD_APDU_Command *cmd,
                               CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || cmd->p2 != 0x00u) {
    rsp->sw = 0x6A86u;
    return;
  }
  if (!ctx->selected) {
    rsp->sw = 0x6985u;
    return;
  }
  if (cmd->has_lc) {
    rsp->sw = 0x6700u;
    return;
  }
  if (!cmd->has_le || cmd->le != 1u) {
    rsp->sw = 0x6C01u;
    return;
  }

  rsp->data[0] = kDemoVersion;
  rsp->len = 1u;
  rsp->sw = 0x9000u;
}

static void handle_get_challenge(const CCCD_Applet_Context *ctx,
                                 const CCCD_APDU_Command *cmd,
                                 CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || cmd->p2 != 0x00u) {
    rsp->sw = 0x6A86u;
    return;
  }
  if (!ctx->selected) {
    rsp->sw = 0x6985u;
    return;
  }
  if (cmd->has_lc || !cmd->has_le || cmd->le == 0u || cmd->le > kMaxChallengeLen) {
    rsp->sw = 0x6700u;
    return;
  }
  if (ctx->csrng == NULL) {
    rsp->sw = 0x6F00u;
    return;
  }

  const size_t blocks = ((size_t)cmd->le + 15u) / 16u;
  uint32_t words[2u * HAL_CSRNG_BLOCK_WORDS];
  if (HAL_CSRNG_Generate(ctx->csrng, words, blocks * HAL_CSRNG_BLOCK_WORDS) != HAL_OK) {
    rsp->sw = 0x6F00u;
    return;
  }

  for (size_t i = 0u; i < (size_t)cmd->le; ++i) {
    const uint32_t w = words[i / 4u];
    rsp->data[i] = (uint8_t)(w >> (8u * (i % 4u)));
  }
  rsp->len = (size_t)cmd->le;
  rsp->sw = 0x9000u;
}

static void handle_echo_chain(const CCCD_Applet_Context *ctx,
                              const CCCD_APDU_Command *cmd,
                              CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || cmd->p2 != 0x00u) {
    rsp->sw = 0x6A86u;
    return;
  }
  if (!ctx->selected) {
    rsp->sw = 0x6985u;
    return;
  }
  if (!cmd->has_lc || cmd->lc == 0u || cmd->lc > kMaxEchoLen) {
    rsp->sw = 0x6700u;
    return;
  }
  if (cmd->has_le && cmd->le < (uint16_t)cmd->lc) {
    rsp->sw = (uint16_t)(0x6C00u | cmd->lc);
    return;
  }

  copy_bytes(rsp->data, cmd->data, cmd->lc);
  rsp->len = cmd->lc;
  rsp->sw = 0x9000u;
}

static void handle_wtx_test(const CCCD_Applet_Context *ctx,
                            const CCCD_APDU_Command *cmd,
                            CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || cmd->p2 != 0x00u) {
    rsp->sw = 0x6A86u;
    return;
  }
  if (!ctx->selected) {
    rsp->sw = 0x6985u;
    return;
  }
  if (cmd->has_lc) {
    rsp->sw = 0x6700u;
    return;
  }
  if (cmd->has_le && cmd->le != 2u) {
    rsp->sw = 0x6C02u;
    return;
  }

  if (ctx->wtx_cb != NULL) {
    if (ctx->wtx_cb(ctx->wtx_ctx, 2u) != HAL_OK) {
      rsp->sw = 0x6F00u;
      return;
    }
    for (volatile uint32_t i = 0u; i < kWtxWorkIters; ++i) {
    }
  }

  rsp->data[0] = 0x4Fu; /* 'O' */
  rsp->data[1] = 0x4Bu; /* 'K' */
  rsp->len = 2u;
  rsp->sw = 0x9000u;
}

static void handle_config_uid(const CCCD_Applet_Context *ctx,
                              const CCCD_APDU_Command *cmd,
                              CCCD_APDU_Response *rsp) {
  if (cmd->p1 != 0x00u || (cmd->p2 != 0x00u && cmd->p2 != 0x01u)) {
    rsp->sw = 0x6A86u;
    return;
  }
  if (cmd->has_lc) {
    rsp->sw = 0x6700u;
    return;
  }
  if (ctx->uid_mode_cb != NULL) {
    if (ctx->uid_mode_cb(ctx->uid_mode_ctx, cmd->p2 == 0x01u) != HAL_OK) {
      rsp->sw = 0x6F00u;
      return;
    }
  }
  rsp->sw = 0x9000u;
}

void CCCD_Applet_HandleCommand(CCCD_Applet_Context *ctx,
                               const CCCD_APDU_Command *cmd,
                               CCCD_APDU_Response *rsp) {
  if (rsp == NULL) {
    return;
  }
  rsp->len = 0u;
  rsp->sw = 0x6F00u;

  if (ctx == NULL || cmd == NULL) {
    return;
  }

  if (cmd->cla == 0x00u && cmd->ins == 0xA4u) {
    handle_select(ctx, cmd, rsp);
  } else if (cmd->cla == 0x80u && cmd->ins == 0xCAu) {
    handle_get_version(ctx, cmd, rsp);
  } else if (cmd->cla == 0x00u && cmd->ins == 0x84u) {
    handle_get_challenge(ctx, cmd, rsp);
  } else if (cmd->cla == 0x80u && cmd->ins == 0xE0u) {
    handle_echo_chain(ctx, cmd, rsp);
  } else if (cmd->cla == 0x80u && cmd->ins == 0xF0u) {
    handle_wtx_test(ctx, cmd, rsp);
  } else if (cmd->cla == 0x80u && cmd->ins == 0xF2u) {
    handle_config_uid(ctx, cmd, rsp);
  } else {
    rsp->sw = (cmd->cla == 0x00u || cmd->cla == 0x80u) ? 0x6D00u : 0x6E00u;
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
    rsp.sw = 0x6700u;
  } else {
    CCCD_Applet_HandleCommand(ctx, &cmd, &rsp);
  }
  return CCCD_APDU_Serialize(&rsp, raw_rsp, max_raw_rsp_len, raw_rsp_len);
}
