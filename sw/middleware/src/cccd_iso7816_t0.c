#include "cccd_iso7816_t0.h"

_Static_assert(sizeof(ISO7816_T0_Header) == 5, "T=0 header must be five bytes");
_Static_assert(CCCD_APDU_AID_LEN <= CCCD_APDU_MAX_DATA,
               "AID length exceeds APDU data buffer");
_Static_assert(CCCD_APDU_MAX_ECHO_LEN <= CCCD_APDU_MAX_DATA,
               "Echo length exceeds APDU data buffer");

HAL_StatusTypeDef ISO7816_T0_ReadHeader(const ISO7816_HandleTypeDef *card,
                                        ISO7816_T0_Header *header) {
  return HAL_ISO7816_Receive(card, (uint8_t *)header, sizeof(*header));
}

HAL_StatusTypeDef ISO7816_T0_ReadBody(const ISO7816_HandleTypeDef *card,
                                      uint8_t ins, uint8_t *data, size_t length) {
  // An ACK equal to INS requests all the remaining data bytes.
  if (HAL_ISO7816_Transmit(card, &ins, 1) != HAL_OK) {
    return HAL_ERROR;
  }
  return HAL_ISO7816_Receive(card, data, length);
}

HAL_StatusTypeDef ISO7816_T0_Reply(const ISO7816_HandleTypeDef *card, uint8_t ins,
                                   const uint8_t *data, size_t length, uint16_t status) {
  if (length != 0 && (HAL_ISO7816_Transmit(card, &ins, 1) != HAL_OK ||
                      HAL_ISO7816_Transmit(card, data, length) != HAL_OK)) {
    return HAL_ERROR;
  }
  const uint8_t status_bytes[] = {(uint8_t)(status >> 8), (uint8_t)status};
  return HAL_ISO7816_Transmit(card, status_bytes, sizeof(status_bytes));
}

static bool t0_is_case3_instruction(const ISO7816_T0_Header *header) {
  return (header->cla == CCCD_APDU_CLA_ISO &&
          header->ins == CCCD_APDU_INS_SELECT) ||
         (header->cla == CCCD_APDU_CLA_PROPRIETARY &&
          header->ins == CCCD_APDU_INS_ECHO);
}

/* Check whether a Case 3 T=0 command should ACK and receive its P3 body bytes
 * rather than letting the applet reject invalid headers immediately. */
static bool t0_should_read_body(const ISO7816_T0_Header *header,
                                const CCCD_Applet_Context *applet) {
  if (header->cla == CCCD_APDU_CLA_ISO &&
      header->ins == CCCD_APDU_INS_SELECT) {
    return header->p1 == CCCD_APDU_SELECT_P1 &&
           header->p2 == CCCD_APDU_SELECT_P2 &&
           header->p3 == CCCD_APDU_AID_LEN;
  }
  if (header->cla == CCCD_APDU_CLA_PROPRIETARY &&
      header->ins == CCCD_APDU_INS_ECHO) {
    return header->p1 == 0x00u && header->p2 == 0x00u && applet->selected &&
           header->p3 > 0u && header->p3 <= CCCD_APDU_MAX_ECHO_LEN;
  }
  return false;
}

HAL_StatusTypeDef ISO7816_T0_ProcessApdu(const ISO7816_HandleTypeDef *card,
                                         CCCD_Applet_Context *applet) {
  if (card == NULL || applet == NULL) {
    return HAL_ERROR;
  }

  ISO7816_T0_Header header;
  if (ISO7816_T0_ReadHeader(card, &header) != HAL_OK) {
    return HAL_ERROR;
  }

  CCCD_APDU_Command cmd;
  cmd.cla = header.cla;
  cmd.ins = header.ins;
  cmd.p1 = header.p1;
  cmd.p2 = header.p2;
  cmd.lc = 0u;
  cmd.le = 0u;
  cmd.has_lc = false;
  cmd.has_le = false;

  if (t0_is_case3_instruction(&header)) {
    if (t0_should_read_body(&header, applet)) {
      if (ISO7816_T0_ReadBody(card, header.ins, cmd.data, header.p3) != HAL_OK) {
        return HAL_ERROR;
      }
      cmd.has_lc = true;
      cmd.lc = header.p3;
    } else if (header.p3 != 0u) {
      cmd.has_lc = true;
      cmd.lc = header.p3;
    }
  } else if (header.cla == CCCD_APDU_CLA_PROPRIETARY &&
             header.ins == CCCD_APDU_INS_CONFIG_UID) {
    /* Case 1 config command: no body, no response data. */
  } else {
    cmd.has_le = true;
    cmd.le = (header.p3 == 0u) ? 256u : (uint16_t)header.p3;
  }

  CCCD_APDU_Response rsp;
  CCCD_Applet_HandleCommand(applet, &cmd, &rsp);
  return ISO7816_T0_Reply(card, header.ins, rsp.data, rsp.len, rsp.sw);
}
