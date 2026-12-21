#include "cccd.h"
#include "cccd_apdu.h"
#include "cccd_hal_iso14443.h"
#include "cccd_hal_iso7816.h"
#include "cccd_hal_rng.h"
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
    return HAL_ISO14443_ConfigureUid(nfc, 0x0044u, 0x20u, kUid7, sizeof(kUid7));
  }
  return HAL_ISO14443_ConfigureUid(nfc, 0x0004u, 0x20u, kDefaultUid4,
                                   sizeof(kDefaultUid4));
}

static void on_nfc_session_reset(void *ctx) {
  CCCD_Applet_ResetSession((CCCD_Applet_Context *)ctx);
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

  const RNG_HandleTypeDef rng = {
      .EntropySrcInstance = CCCD_ENTROPY_SRC_BASE,
      .CsrngInstance = CCCD_CSRNG_BASE,
  };
  const RNG_HandleTypeDef *const rng_ptr =
      (HAL_RNG_Init(&rng) == HAL_OK) ? &rng : NULL;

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

  CCCD_Applet_Init(&g_contact_applet, rng_ptr, NULL, NULL, apply_uid_mode,
                   (void *)&nfc);
  CCCD_Applet_Init(&g_nfc_applet, rng_ptr, send_wtx, &g_tcl, apply_uid_mode,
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
      if (!contact_faulted && HAL_ISO7816_HasRxByte(&contact)) {
        if (ISO7816_T0_ProcessApdu(&contact, &g_contact_applet) != HAL_OK) {
          CCCD_Applet_ResetSession(&g_contact_applet);
          contact_faulted = true;
        }
      }
    }

    /* Non-blocking ISO 14443A contactless poll. */
    (void)ISO14443_TCL_Poll(&g_tcl);
  }
}
