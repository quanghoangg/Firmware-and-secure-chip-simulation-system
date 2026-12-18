#include "cccd.h"
#include "cccd_apdu.h"
#include "cccd_hal_csrng.h"
#include "cccd_hal_entropy_src.h"
#include "cccd_hal_iso14443.h"
#include "cccd_hal_iso7816.h"
#include "cccd_hal_uart.h"
#include "cccd_iso14443_tcl.h"
#include "cccd_iso7816_t0.h"

static const uint8_t kDefaultUid4[4] = {0x43u, 0x43u, 0x43u, 0x44u};
static const uint8_t kUid7[7] = {0x04u, 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u};

static ISO14443_TCL_Context g_tcl;
static CCCD_Applet_Context g_nfc_applet;
static CCCD_Applet_Context g_contact_applet;

static HAL_StatusTypeDef send_wtx(void *ctx, uint8_t wtxm) {
  return ISO14443_TCL_SendWTX((ISO14443_TCL_Context *)ctx, wtxm);
}

static HAL_StatusTypeDef apply_uid_mode(void *ctx, bool uid_7byte) {
  const ISO14443_HandleTypeDef *const nfc = (const ISO14443_HandleTypeDef *)ctx;
  if (uid_7byte) {
    return HAL_ISO14443_ConfigureUid(nfc, 0x0044u, 0x20u, kUid7, 7u);
  }
  return HAL_ISO14443_ConfigureUid(nfc, 0x0004u, 0x20u, kDefaultUid4, 4u);
}

static void on_nfc_session_reset(void *ctx) {
  CCCD_Applet_ResetSession((CCCD_Applet_Context *)ctx);
}

static bool iso7816_has_rx_byte(const ISO7816_HandleTypeDef *card) {
  const ISO7816_TypeDef *const regs = (const ISO7816_TypeDef *)card->Instance;
  const uint32_t mask = CCCD_BIT(ISO7816_STATUS_SESSION_ACTIVE_BIT) |
                        CCCD_BIT(ISO7816_STATUS_ATR_DONE_BIT) |
                        CCCD_BIT(ISO7816_STATUS_RX_READY_BIT);
  return (regs->STATUS & mask) == mask;
}

static HAL_StatusTypeDef handle_iso7816_command(
    const ISO7816_HandleTypeDef *card, CCCD_Applet_Context *applet) {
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

  if (header.cla == 0x00u && header.ins == 0xA4u) {
    if (header.p1 == 0x04u && header.p2 == 0x0Cu && header.p3 == 6u) {
      if (ISO7816_T0_ReadBody(card, header.ins, cmd.data, header.p3) != HAL_OK) {
        return HAL_ERROR;
      }
      cmd.has_lc = true;
      cmd.lc = header.p3;
    } else if (header.p3 != 0u) {
      cmd.has_lc = true;
      cmd.lc = header.p3;
    }
  } else if (header.cla == 0x80u && header.ins == 0xE0u) {
    if (header.p1 == 0x00u && header.p2 == 0x00u && applet->selected &&
        header.p3 > 0u && header.p3 <= 160u) {
      if (ISO7816_T0_ReadBody(card, header.ins, cmd.data, header.p3) != HAL_OK) {
        return HAL_ERROR;
      }
      cmd.has_lc = true;
      cmd.lc = header.p3;
    } else if (header.p3 != 0u) {
      cmd.has_lc = true;
      cmd.lc = header.p3;
    }
  } else if (header.cla == 0x80u && header.ins == 0xF2u) {
    /* Case 1 config command: no body, no response data. */
  } else {
    cmd.has_le = true;
    cmd.le = (header.p3 == 0u) ? 256u : (uint16_t)header.p3;
  }

  CCCD_APDU_Response rsp;
  CCCD_Applet_HandleCommand(applet, &cmd, &rsp);
  return ISO7816_T0_Reply(card, header.ins, rsp.data, rsp.len, rsp.sw);
}

int main(void) {
  const UART_HandleTypeDef console = {
      .Instance = CCCD_UART1_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  static const uint8_t banner[] =
      "Dual-interface CCCD ready (ISO 7816 contact + ISO 14443A contactless).\r\n"
      "Type 'iso' or 'nfc' in VP console (vp:>>).\r\n";
  if (HAL_UART_Init(&console) == HAL_OK) {
    (void)HAL_UART_Transmit(&console, banner, sizeof(banner) - 1u);
  }

  const ENTROPY_SRC_HandleTypeDef entropy = {
      .Instance = CCCD_ENTROPY_SRC_BASE,
      .RouteToSoftware = false,
  };
  const CSRNG_HandleTypeDef csrng = {
      .Instance = CCCD_CSRNG_BASE,
      .EnableSoftwareApp = true,
  };
  const CSRNG_HandleTypeDef *csrng_ptr = NULL;
  if (HAL_ENTROPY_SRC_Init(&entropy) == HAL_OK &&
      HAL_CSRNG_Init(&csrng) == HAL_OK &&
      HAL_CSRNG_Instantiate(&csrng) == HAL_OK) {
    csrng_ptr = &csrng;
  }

  const ISO7816_HandleTypeDef contact = {.Instance = CCCD_ISO7816_BASE};
  const ISO14443_HandleTypeDef nfc = {.Instance = CCCD_ISO14443_BASE};
  const ISO14443_ConfigTypeDef nfc_cfg = {
      .Atqa = 0x0004u,
      .Sak = 0x20u,
      .Uid = {0x43u, 0x43u, 0x43u, 0x44u, 0x00u, 0x00u, 0x00u},
      .UidLen = 4u,
      .AutoAnticoll = true,
      .AutoCrcTx = true,
  };
  (void)HAL_ISO14443_Init(&nfc, &nfc_cfg);

  CCCD_Applet_Init(&g_contact_applet, csrng_ptr, NULL, NULL, apply_uid_mode,
                   (void *)&nfc);
  CCCD_Applet_Init(&g_nfc_applet, csrng_ptr, send_wtx, &g_tcl, apply_uid_mode,
                   (void *)&nfc);
  ISO14443_TCL_Init(&g_tcl, &nfc, CCCD_Applet_HandleRaw, on_nfc_session_reset,
                    &g_nfc_applet);

  bool contact_active = false;
  bool contact_faulted = false;
  for (;;) {
    /* Non-blocking ISO 7816 contact poll. */
    if (!HAL_ISO7816_IsReady(&contact)) {
      if (contact_active) {
        CCCD_Applet_ResetSession(&g_contact_applet);
        contact_active = false;
        contact_faulted = false;
      }
    } else {
      contact_active = true;
      if (!contact_faulted && iso7816_has_rx_byte(&contact)) {
        if (handle_iso7816_command(&contact, &g_contact_applet) != HAL_OK) {
          CCCD_Applet_ResetSession(&g_contact_applet);
          contact_faulted = true;
        }
      }
    }

    /* Non-blocking ISO 14443A contactless poll. */
    (void)ISO14443_TCL_Poll(&g_tcl);
  }
}
