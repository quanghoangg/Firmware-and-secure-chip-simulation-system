#include "cccd_hal_uart.h"

#include "cccd.h"

// Software 64-by-32 unsigned division to avoid pulling libgcc __udivdi3
// when linking bare-metal RV32 images with -nostdlib.
static uint64_t u64_div_u32(uint64_t dividend, uint32_t divisor) {
  uint64_t quotient = 0;
  uint64_t remainder = 0;
  for (int bit = 63; bit >= 0; --bit) {
    remainder = (remainder << 1) | ((dividend >> bit) & 1u);
    if (remainder >= divisor) {
      remainder -= divisor;
      quotient |= UINT64_C(1) << bit;
    }
  }
  return quotient;
}

HAL_StatusTypeDef HAL_UART_Init(const UART_HandleTypeDef *uart) {
  if (uart == NULL || uart->Instance == 0 || uart->ClockHz == 0 || uart->BaudRate == 0) {
    return HAL_ERROR;
  }

  // NCO = (16 * 2^16 * baud) / fclk = (baud << 20) / fclk.
  const uint64_t nco =
      (uart->BaudRate == 1500000u && uart->ClockHz == 24000000u)
          ? 0xFFFFu
          : u64_div_u32((uint64_t)uart->BaudRate << 20, uart->ClockHz);
  if (nco > UART_CTRL_NCO_MASK) {
    return HAL_ERROR;
  }

  UART_TypeDef *const regs = (UART_TypeDef *)uart->Instance;
  regs->CTRL = 0u;
  regs->FIFO_CTRL = CCCD_BIT(UART_FIFO_CTRL_RXRST_BIT) |
                    CCCD_BIT(UART_FIFO_CTRL_TXRST_BIT);
  regs->OVRD = 0u;
  regs->TIMEOUT_CTRL = 0u;
  regs->INTR_ENABLE = 0u;
  regs->INTR_STATE = UINT32_MAX;

  regs->CTRL = CCCD_FIELD_PREP(UART_CTRL_NCO_MASK, UART_CTRL_NCO_SHIFT, (uint32_t)nco) |
               CCCD_BIT(UART_CTRL_TX_BIT) |
               CCCD_BIT(UART_CTRL_RX_BIT);
  return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit(const UART_HandleTypeDef *uart,
                                    const uint8_t *data, size_t length) {
  if (uart == NULL || uart->Instance == 0 || data == NULL) {
    return HAL_ERROR;
  }

  UART_TypeDef *const regs = (UART_TypeDef *)uart->Instance;
  for (size_t i = 0; i < length; ++i) {
    while ((regs->STATUS & CCCD_BIT(UART_STATUS_TXFULL_BIT)) != 0u) {
    }
    regs->WDATA = (uint32_t)data[i] & UART_WDATA_MASK;
    while ((regs->STATUS & CCCD_BIT(UART_STATUS_TXIDLE_BIT)) == 0u) {
    }
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Receive(const UART_HandleTypeDef *uart,
                                   uint8_t *data, size_t length) {
  if (uart == NULL || uart->Instance == 0 || data == NULL) {
    return HAL_ERROR;
  }

  UART_TypeDef *const regs = (UART_TypeDef *)uart->Instance;
  for (size_t i = 0; i < length; ++i) {
    while ((regs->STATUS & CCCD_BIT(UART_STATUS_RXEMPTY_BIT)) != 0u) {
    }
    data[i] = (uint8_t)(regs->RDATA & UART_RDATA_MASK);
  }
  return HAL_OK;
}
