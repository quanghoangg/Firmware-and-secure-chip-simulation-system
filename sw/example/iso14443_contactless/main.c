#include "cccd.h"
#include "cccd_apdu.h"
#include "cccd_hal_csrng.h"
#include "cccd_hal_entropy_src.h"
#include "cccd_hal_iso14443.h"
#include "cccd_hal_uart.h"
#include "cccd_iso14443_tcl.h"

static const uint8_t kDefaultUid4[4] = {0x43u, 0x43u, 0x43u, 0x44u};
static const uint8_t kUid7[7] = {0x04u, 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u};

static ISO14443_TCL_Context g_tcl;
static CCCD_Applet_Context g_applet;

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

static void on_session_reset(void *ctx) {
  CCCD_Applet_ResetSession((CCCD_Applet_Context *)ctx);
}

int main(void) {
  const UART_HandleTypeDef console = {
      .Instance = CCCD_UART1_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  static const uint8_t banner[] =
      "ISO 14443A contactless card ready.\r\n"
      "Type 'nfc' in VP console (vp:>>) to start reader test.\r\n";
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

  CCCD_Applet_Init(&g_applet, csrng_ptr, send_wtx, &g_tcl, apply_uid_mode,
                   (void *)&nfc);
  ISO14443_TCL_Init(&g_tcl, &nfc, CCCD_Applet_HandleRaw, on_session_reset,
                    &g_applet);

  for (;;) {
    (void)ISO14443_TCL_Poll(&g_tcl);
  }
}
