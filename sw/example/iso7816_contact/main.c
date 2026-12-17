#include "cccd.h"
#include "cccd_hal_uart.h"
#include "cccd_iso7816_t0.h"

static HAL_StatusTypeDef handle_command(const ISO7816_HandleTypeDef *card, bool *selected) {
  static const uint8_t demo_aid[] = {0xf0, 0x43, 0x43, 0x43, 0x44, 0x01};
  static const uint8_t version = 1;
  ISO7816_T0_Header command;
  if (ISO7816_T0_ReadHeader(card, &command) != HAL_OK) {
    return HAL_ERROR;
  }

  uint16_t status;
  if (command.cla == 0x00 && command.ins == 0xa4) {
    if (command.p1 != 0x04 || command.p2 != 0x0c) {
      status = 0x6a86;
    } else if (command.p3 != sizeof(demo_aid)) {
      status = 0x6700;
    } else {
      uint8_t aid[sizeof(demo_aid)];
      if (ISO7816_T0_ReadBody(card, command.ins, aid, sizeof(aid)) != HAL_OK) {
        return HAL_ERROR;
      }
      unsigned difference = 0;
      for (size_t i = 0; i < sizeof(aid); ++i) {
        difference |= aid[i] ^ demo_aid[i];
      }
      if (difference == 0) {
        *selected = true;
        status = 0x9000;
      } else {
        status = 0x6a82;
      }
    }
  } else if (command.cla == 0x80 && command.ins == 0xca) {
    if (command.p1 != 0 || command.p2 != 0) {
      status = 0x6a86;
    } else if (!*selected) {
      status = 0x6985;
    } else if (command.p3 != 1) {
      status = 0x6c01;
    } else {
      return ISO7816_T0_Reply(card, command.ins, &version, sizeof(version), 0x9000);
    }
  } else {
    status = command.cla == 0x00 || command.cla == 0x80 ? 0x6d00 : 0x6e00;
  }
  return ISO7816_T0_Reply(card, command.ins, NULL, 0, status);
}

int main(void) {
  const UART_HandleTypeDef console = {
      .Instance = CCCD_UART1_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  static const uint8_t banner[] =
      "ISO 7816 contact card ready.\r\n"
      "Type 'iso' in VP console (vp:>>) to start reader test.\r\n";
  if (HAL_UART_Init(&console) == HAL_OK) {
    (void)HAL_UART_Transmit(&console, banner, sizeof(banner) - 1);
  }

  const ISO7816_HandleTypeDef card = {.Instance = CCCD_ISO7816_BASE};
  for (;;) {
    while (!HAL_ISO7816_IsReady(&card)) {
    }
    bool selected = false;
    while (handle_command(&card, &selected) == HAL_OK) {
    }
    // A contact reset discards the incomplete command and starts a new session.
    while (HAL_ISO7816_IsReady(&card)) {
    }
  }
}
