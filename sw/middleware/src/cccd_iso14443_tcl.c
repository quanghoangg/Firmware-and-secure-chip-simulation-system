#include "cccd_iso14443_tcl.h"

/* ISO/IEC 14443-4 Table 1: FSD/FSC values indexed by FSDI/FSCI (0..8). */
static const uint16_t kFsdTable[9] = {
    16u, 24u, 32u, 40u, 48u, 64u, 96u, 128u, 256u,
};

/*
 * ATS payload (excluding 2-byte CRC_A appended by hardware):
 *   TL  = 0x09 (9 bytes total)
 *   T0  = 0x72 (TA1, TB1, TC1 present; FSCI=2 => FSC=32 bytes)
 *   TA1 = 0x00 (106 kbps only, symmetric)
 *   TB1 = 0x40 (FWI=4, SFGI=0)
 *   TC1 = 0x00 (no NAD, no CID)
 *   Historical bytes = "CCCD"
 */
static const uint8_t kAtsResponse[] = {
    0x09u, 0x72u, 0x00u, 0x40u, 0x00u, 'C', 'C', 'C', 'D',
};

enum {
  kWtxPollLimit = 5000000u,
  kFrameOverheadBytes = 3u, /* 1-byte PCB + 2-byte hardware CRC_A */

  /* Activation and PPS command bytes. */
  kCmdRats = 0xE0u,
  kPpsPrefixMask = 0xF0u,
  kPpsPrefix = 0xD0u,
  kPps0NoPps1 = 0x01u,
  kPps0WithPps1 = 0x11u,
  kCidRfu = 0x0Fu,
  kCidMask = 0x0Fu,

  /* ISO/IEC 14443-4 PCB bitfields and block discriminators. */
  kPcbBlockNumBit = 0x01u,
  kPcbNadBit = 0x04u,
  kPcbCidBit = 0x08u,
  kPcbChainingBit = 0x10u,
  kPcbNakBit = 0x10u,

  kPcbIBlockBase = 0x02u,
  kPcbIBlockMask = 0xE2u,
  kPcbRBlockBase = 0xA2u,
  kPcbRBlockMask = 0xE6u,
  kPcbSBlockBase = 0xC2u,
  kPcbSBlockMask = 0xC7u,
  kPcbSWtxBase = 0xF2u,
  kPcbSExactMask = 0xF7u,
  kSTypeDeselect = 0x00u,

  kWtxmMask = 0x3Fu,
  kMaxWtxm = 59u,

  /* Fallback status words for T=CL framing/handler errors. */
  kSwWrongLength = 0x6700u,
  kSwInternalError = 0x6F00u,
};

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t len) {
  for (size_t i = 0u; i < len; ++i) {
    dst[i] = src[i];
  }
}

static bool recv_valid_frame(const ISO14443_HandleTypeDef *hal,
                             uint8_t *rx, size_t max_len, size_t *rx_len) {
  bool crc_ok = false;
  bool parity_err = false;
  if (HAL_ISO14443_RecvFrame(hal, rx, max_len, rx_len, &crc_ok,
                             &parity_err) != HAL_OK) {
    return false;
  }
  /* ISO/IEC 14443-4 Section 7.5.5.2: stay silent on CRC or parity errors. */
  return crc_ok && !parity_err && *rx_len > 0u;
}

static bool parse_optional_cid(const ISO14443_TCL_Context *ctx,
                               const uint8_t *rx, size_t rx_len,
                               size_t *inf_offset) {
  if ((rx[0] & kPcbCidBit) == 0u) {
    *inf_offset = 1u;
    return true;
  }
  if (rx_len < 2u || (rx[1] & kCidMask) != ctx->cid) {
    return false;
  }
  *inf_offset = 2u;
  return true;
}

static void reset_session_state(ISO14443_TCL_Context *ctx, bool notify) {
  ctx->activated = false;
  ctx->pps_allowed = false;
  ctx->cid = 0u;
  /* ISO/IEC 14443-4 Section 7.5.3 Rule B: PICC block number initializes to 1. */
  ctx->picc_bn = 1u;
  ctx->max_frame_size = ISO14443_TCL_FSC;
  ctx->rx_chaining = false;
  ctx->rx_apdu_len = 0u;
  ctx->tx_chaining = false;
  ctx->tx_apdu_len = 0u;
  ctx->tx_apdu_offset = 0u;
  ctx->has_last_tx = false;
  ctx->last_tx_len = 0u;
  if (notify && ctx->reset_handler != NULL) {
    ctx->reset_handler(ctx->user_ctx);
  }
}

static HAL_StatusTypeDef send_and_record(ISO14443_TCL_Context *ctx,
                                         const uint8_t *frame, size_t len) {
  if (len > sizeof(ctx->last_tx)) {
    return HAL_ERROR;
  }
  copy_bytes(ctx->last_tx, frame, len);
  ctx->last_tx_len = len;
  ctx->has_last_tx = true;
  return HAL_ISO14443_SendFrame(ctx->hal, ctx->last_tx, ctx->last_tx_len, false);
}

static HAL_StatusTypeDef retransmit_last(ISO14443_TCL_Context *ctx) {
  if (!ctx->has_last_tx || ctx->last_tx_len == 0u) {
    return HAL_OK;
  }
  return HAL_ISO14443_SendFrame(ctx->hal, ctx->last_tx, ctx->last_tx_len, false);
}

static HAL_StatusTypeDef send_r_ack(ISO14443_TCL_Context *ctx, bool record) {
  const uint8_t rack[1] = {
      (uint8_t)(kPcbRBlockBase | (ctx->picc_bn & kPcbBlockNumBit)),
  };
  if (record) {
    return send_and_record(ctx, rack, sizeof(rack));
  }
  return HAL_ISO14443_SendFrame(ctx->hal, rack, sizeof(rack), false);
}

static HAL_StatusTypeDef send_tx_chunk(ISO14443_TCL_Context *ctx) {
  size_t max_inf = (ctx->max_frame_size > kFrameOverheadBytes)
                       ? (size_t)(ctx->max_frame_size - kFrameOverheadBytes)
                       : 1u;
  if (max_inf + 1u > sizeof(ctx->last_tx)) {
    max_inf = sizeof(ctx->last_tx) - 1u;
  }

  const size_t remaining = (ctx->tx_apdu_len >= ctx->tx_apdu_offset)
                               ? (ctx->tx_apdu_len - ctx->tx_apdu_offset)
                               : 0u;
  const bool more = remaining > max_inf;
  const size_t chunk_len = more ? max_inf : remaining;

  uint8_t frame[ISO14443_TCL_MAX_FRAME_SIZE];
  frame[0] = (uint8_t)(kPcbIBlockBase | (more ? kPcbChainingBit : 0x00u) |
                       (ctx->picc_bn & kPcbBlockNumBit));
  copy_bytes(&frame[1], &ctx->tx_apdu[ctx->tx_apdu_offset], chunk_len);

  ctx->tx_apdu_offset += chunk_len;
  ctx->tx_chaining = more;
  return send_and_record(ctx, frame, 1u + chunk_len);
}

static void handle_rats(ISO14443_TCL_Context *ctx, uint8_t param) {
  const uint8_t fsdi = (uint8_t)((param >> 4) & 0x0Fu);
  const uint8_t cid = (uint8_t)(param & kCidMask);
  if (cid == kCidRfu) {
    return; /* CID=15 is RFU per ISO/IEC 14443-4 Section 5.1. */
  }

  const uint16_t fsd = (fsdi <= 8u) ? kFsdTable[fsdi] : 256u;
  uint16_t eff_fs = (fsd < ISO14443_TCL_FSC) ? fsd : ISO14443_TCL_FSC;
  if (eff_fs > ISO14443_TCL_MAX_FRAME_SIZE) {
    eff_fs = ISO14443_TCL_MAX_FRAME_SIZE;
  }

  reset_session_state(ctx, true);
  ctx->activated = true;
  ctx->pps_allowed = true;
  ctx->cid = cid;
  ctx->max_frame_size = eff_fs;

  (void)HAL_ISO14443_SendFrame(ctx->hal, kAtsResponse, sizeof(kAtsResponse), false);
}

static void handle_pps(ISO14443_TCL_Context *ctx, const uint8_t *rx, size_t rx_len) {
  if ((rx[0] & kCidMask) != ctx->cid || rx_len < 2u || rx_len > 3u) {
    return;
  }
  const uint8_t pps0 = rx[1];
  if (pps0 == kPps0NoPps1) {
    if (rx_len != 2u) {
      return;
    }
  } else if (pps0 == kPps0WithPps1) {
    /* Only 106 kbps (DSI=0, DRI=0 => PPS1=0x00) is supported. */
    if (rx_len != 3u || rx[2] != 0x00u) {
      return;
    }
  } else {
    return;
  }

  ctx->pps_allowed = false;
  const uint8_t rsp[1] = {rx[0]};
  (void)HAL_ISO14443_SendFrame(ctx->hal, rsp, sizeof(rsp), false);
}

static void handle_i_block(ISO14443_TCL_Context *ctx, uint8_t pcb,
                           const uint8_t *inf, size_t inf_len) {
  if ((pcb & kPcbNadBit) != 0u) {
    return; /* NAD not supported (TC1 = 0x00). */
  }
  ctx->pps_allowed = false;

  const uint8_t rx_bn = (uint8_t)(pcb & kPcbBlockNumBit);
  const bool chaining = (pcb & kPcbChainingBit) != 0u;

  if (rx_bn == ctx->picc_bn) {
    /* Retransmitted I-block from PCD: retransmit our last block without toggling. */
    (void)retransmit_last(ctx);
    return;
  }

  /* Rule E: received I-block with bn != picc_bn -> toggle picc_bn. */
  ctx->picc_bn = rx_bn;
  ctx->tx_chaining = false;

  if (!ctx->rx_chaining) {
    ctx->rx_apdu_len = 0u;
  }

  if (ctx->rx_apdu_len + inf_len > sizeof(ctx->rx_apdu)) {
    ctx->rx_chaining = false;
    ctx->rx_apdu_len = 0u;
    if (!chaining) {
      ctx->tx_apdu[0] = (uint8_t)(kSwWrongLength >> 8);
      ctx->tx_apdu[1] = (uint8_t)(kSwWrongLength & 0xFFu);
      ctx->tx_apdu_len = 2u;
      ctx->tx_apdu_offset = 0u;
      (void)send_tx_chunk(ctx);
    }
    return;
  }

  copy_bytes(&ctx->rx_apdu[ctx->rx_apdu_len], inf, inf_len);
  ctx->rx_apdu_len += inf_len;

  if (chaining) {
    ctx->rx_chaining = true;
    (void)send_r_ack(ctx, true);
    return;
  }

  /* Complete C-APDU assembled: invoke handler and transmit R-APDU. */
  ctx->rx_chaining = false;
  size_t rsp_len = 0u;
  bool ok = false;
  if (ctx->apdu_handler != NULL) {
    ok = ctx->apdu_handler(ctx->user_ctx, ctx->rx_apdu, ctx->rx_apdu_len,
                           ctx->tx_apdu, &rsp_len, sizeof(ctx->tx_apdu));
  }
  if (!ok || rsp_len == 0u || rsp_len > sizeof(ctx->tx_apdu)) {
    ctx->tx_apdu[0] = (uint8_t)(kSwInternalError >> 8);
    ctx->tx_apdu[1] = (uint8_t)(kSwInternalError & 0xFFu);
    rsp_len = 2u;
  }

  /* Abort silently if session was torn down during WTX handling. */
  if (!ctx->activated || !HAL_ISO14443_IsActive(ctx->hal)) {
    return;
  }

  ctx->tx_apdu_len = rsp_len;
  ctx->tx_apdu_offset = 0u;
  (void)send_tx_chunk(ctx);
}

static void handle_r_block(ISO14443_TCL_Context *ctx, uint8_t pcb) {
  ctx->pps_allowed = false;
  const uint8_t rx_bn = (uint8_t)(pcb & kPcbBlockNumBit);
  const bool is_nak = (pcb & kPcbNakBit) != 0u;

  if (is_nak) {
    if (rx_bn == ctx->picc_bn && ctx->has_last_tx) {
      (void)retransmit_last(ctx);
    } else {
      /* PCD's previous block was not received by PICC: send R(ACK) with picc_bn. */
      (void)send_r_ack(ctx, false);
    }
    return;
  }

  /* R(ACK) */
  if (ctx->tx_chaining && rx_bn != ctx->picc_bn) {
    /* Rule E: toggle picc_bn and advance to next chained TX I-block. */
    ctx->picc_bn = rx_bn;
    (void)send_tx_chunk(ctx);
    return;
  }
  if (ctx->tx_chaining || (rx_bn == ctx->picc_bn && ctx->has_last_tx)) {
    (void)retransmit_last(ctx);
    return;
  }
  (void)send_r_ack(ctx, false);
}

static void handle_s_block(ISO14443_TCL_Context *ctx, const uint8_t *rx,
                           size_t rx_len, size_t inf_offset) {
  const uint8_t stype = (uint8_t)((rx[0] >> 4) & 0x03u);

  if (stype != kSTypeDeselect || rx_len != inf_offset) {
    return;
  }

  /* S(DESELECT): reply with identical header, halt after TX, and reset session. */
  uint8_t rsp[2];
  copy_bytes(rsp, rx, inf_offset);
  reset_session_state(ctx, true);
  (void)HAL_ISO14443_SendFrame(ctx->hal, rsp, inf_offset, true);
}

void ISO14443_TCL_Init(ISO14443_TCL_Context *ctx,
                       const ISO14443_HandleTypeDef *hal,
                       ISO14443_TCL_ApduHandler apdu_handler,
                       ISO14443_TCL_SessionResetHandler reset_handler,
                       void *user_ctx) {
  if (ctx == NULL) {
    return;
  }
  ctx->hal = hal;
  ctx->apdu_handler = apdu_handler;
  ctx->reset_handler = reset_handler;
  ctx->user_ctx = user_ctx;
  ctx->was_active = false;
  reset_session_state(ctx, false);
}

void ISO14443_TCL_Reset(ISO14443_TCL_Context *ctx) {
  if (ctx == NULL) {
    return;
  }
  reset_session_state(ctx, true);
}

HAL_StatusTypeDef ISO14443_TCL_Poll(ISO14443_TCL_Context *ctx) {
  if (ctx == NULL || ctx->hal == NULL) {
    return HAL_ERROR;
  }

  if (!HAL_ISO14443_IsActive(ctx->hal)) {
    if (ctx->was_active) {
      ctx->was_active = false;
      reset_session_state(ctx, true);
    }
    return HAL_OK;
  }
  ctx->was_active = true;

  if (!HAL_ISO14443_HasRxFrame(ctx->hal)) {
    return HAL_OK;
  }

  uint8_t rx[ISO14443_TCL_MAX_FRAME_SIZE];
  size_t rx_len = 0u;
  if (!recv_valid_frame(ctx->hal, rx, sizeof(rx), &rx_len)) {
    return HAL_OK;
  }

  if (rx_len == 2u && rx[0] == kCmdRats) {
    handle_rats(ctx, rx[1]);
    return HAL_OK;
  }

  if (!ctx->activated) {
    return HAL_OK;
  }

  if (ctx->pps_allowed && (rx[0] & kPpsPrefixMask) == kPpsPrefix) {
    handle_pps(ctx, rx, rx_len);
    return HAL_OK;
  }

  size_t inf_offset = 0u;
  if (!parse_optional_cid(ctx, rx, rx_len, &inf_offset)) {
    return HAL_OK;
  }

  const uint8_t pcb = rx[0];
  if ((pcb & kPcbIBlockMask) == kPcbIBlockBase) {
    handle_i_block(ctx, pcb, &rx[inf_offset], rx_len - inf_offset);
  } else if ((pcb & kPcbRBlockMask) == kPcbRBlockBase) {
    if (rx_len == inf_offset) {
      handle_r_block(ctx, pcb);
    }
  } else if ((pcb & kPcbSBlockMask) == kPcbSBlockBase) {
    handle_s_block(ctx, rx, rx_len, inf_offset);
  }

  return HAL_OK;
}

HAL_StatusTypeDef ISO14443_TCL_SendWTX(ISO14443_TCL_Context *ctx, uint8_t wtxm) {
  if (ctx == NULL || ctx->hal == NULL || !ctx->activated ||
      wtxm == 0u || wtxm > kMaxWtxm) {
    return HAL_ERROR;
  }

  const uint8_t req[2] = {kPcbSWtxBase, (uint8_t)(wtxm & kWtxmMask)};
  const HAL_StatusTypeDef st =
      HAL_ISO14443_SendFrame(ctx->hal, req, sizeof(req), false);
  if (st != HAL_OK) {
    return st;
  }

  for (uint32_t iter = 0u; iter < kWtxPollLimit; ++iter) {
    if (!HAL_ISO14443_IsActive(ctx->hal)) {
      ctx->was_active = false;
      reset_session_state(ctx, true);
      return HAL_ERROR;
    }
    if (!HAL_ISO14443_HasRxFrame(ctx->hal)) {
      continue;
    }

    uint8_t rx[ISO14443_TCL_MAX_FRAME_SIZE];
    size_t rx_len = 0u;
    size_t inf_offset = 0u;
    if (!recv_valid_frame(ctx->hal, rx, sizeof(rx), &rx_len) ||
        !parse_optional_cid(ctx, rx, rx_len, &inf_offset)) {
      continue;
    }

    const uint8_t pcb = rx[0];
    if ((pcb & kPcbSExactMask) == kPcbSWtxBase && rx_len == inf_offset + 1u &&
        (rx[inf_offset] & kWtxmMask) == (wtxm & kWtxmMask)) {
      return HAL_OK;
    }
    if ((pcb & kPcbSExactMask) == kPcbSBlockBase && rx_len == inf_offset) {
      handle_s_block(ctx, rx, rx_len, inf_offset);
      return HAL_ERROR;
    }
  }

  return HAL_TIMEOUT;
}
