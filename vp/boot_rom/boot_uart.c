#include "boot_uart.h"

#include <stdbool.h>

#include "cccd.h"

enum {
  kUartPollLimit = 200000u,
  kUartAllIntrMask = 0xFFFFFFFFu,
};

static uint32_t uart_baud_nco(void) {
  return (uint32_t)((((uint64_t)CCCD_UART_BAUD << 20) / CCCD_CLOCK_HZ) & UART_CTRL_NCO_MASK);
}

static bool uart_wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value) {
  for (unsigned i = 0; i < kUartPollLimit; ++i) {
    if ((*reg & mask) == value) {
      return true;
    }
  }
  return false;
}

static uint64_t u64_divmod_u32(uint64_t num, uint32_t den, uint32_t *rem_out) {
  uint64_t quot = 0u;
  uint64_t rem = 0u;
  if (den == 0u) {
    if (rem_out != NULL) {
      *rem_out = 0u;
    }
    return 0u;
  }
  for (unsigned i = 0; i < 64u; ++i) {
    rem = (rem << 1) | ((num >> 63) & 1u);
    num <<= 1;
    quot <<= 1;
    if (rem >= (uint64_t)den) {
      rem -= (uint64_t)den;
      quot |= 1u;
    }
  }
  if (rem_out != NULL) {
    *rem_out = (uint32_t)rem;
  }
  return quot;
}

void boot_uart1_log(const char *msg) {
  if (msg == NULL) {
    return;
  }
  UART1->CTRL = CCCD_FIELD_PREP(UART_CTRL_NCO_MASK, UART_CTRL_NCO_POS, uart_baud_nco()) |
                UART_CTRL_TX;
  while (*msg != '\0') {
    if (!uart_wait_bits(&UART1->STATUS, UART_STATUS_TXFULL, 0u)) {
      return;
    }
    UART1->WDATA = (uint8_t)*msg++;
  }
  (void)uart_wait_bits(&UART1->STATUS, UART_STATUS_TXIDLE, UART_STATUS_TXIDLE);
}

void boot_uart1_log_u64(uint64_t val) {
  char tmp[20];
  char out[21];
  unsigned len = 0u;
  do {
    uint32_t digit = 0u;
    val = u64_divmod_u32(val, 10u, &digit);
    tmp[len++] = (char)('0' + digit);
  } while (val != 0u);
  for (unsigned i = 0; i < len; ++i) {
    out[i] = tmp[len - 1u - i];
  }
  out[len] = '\0';
  boot_uart1_log(out);
}

void boot_uart1_log_timed_status(const char *status, uint64_t elapsed_cycles) {
  const uint64_t ms = u64_divmod_u32(elapsed_cycles * (uint64_t)1000u, CCCD_CLOCK_HZ, NULL);
  boot_uart1_log(status);
  boot_uart1_log(" (");
  boot_uart1_log_u64(elapsed_cycles);
  boot_uart1_log(" cycles, ");
  boot_uart1_log_u64(ms);
  boot_uart1_log(" ms)\r\n");
}

void boot_uart1_log_progress(const char *label, unsigned pct) {
  if (label == NULL) {
    return;
  }
  if (pct > 100u) {
    pct = 100u;
  }
  // ": [" (3) + 24 bar chars + "] " (2) + 3 digits + "%" (1) + NUL (1) = 34 bytes.
  char bar[40];
  char *p = bar;
  *p++ = ':';
  *p++ = ' ';
  *p++ = '[';
  const unsigned filled = (pct * 24u) / 100u;
  for (unsigned i = 0; i < 24u; ++i) {
    *p++ = i < filled ? '#' : '-';
  }
  *p++ = ']';
  *p++ = ' ';
  if (pct >= 100u) {
    *p++ = '1';
    *p++ = '0';
    *p++ = '0';
  } else {
    *p++ = ' ';
    *p++ = pct >= 10u ? (char)('0' + (pct / 10u)) : ' ';
    *p++ = (char)('0' + (pct % 10u));
  }
  *p++ = '%';
  *p = '\0';

  boot_uart1_log("\r");
  boot_uart1_log(label);
  boot_uart1_log(bar);
}

void boot_uart0_init(void) {
  UART0->CTRL = 0u;
  UART0->FIFO_CTRL = UART_FIFO_CTRL_RXRST | UART_FIFO_CTRL_TXRST;
  UART0->OVRD = 0u;
  UART0->TIMEOUT_CTRL = 0u;
  UART0->INTR_ENABLE = 0u;
  UART0->INTR_STATE = kUartAllIntrMask;

  UART0->CTRL = CCCD_FIELD_PREP(UART_CTRL_NCO_MASK, UART_CTRL_NCO_POS, uart_baud_nco()) |
                UART_CTRL_TX | UART_CTRL_RX;
}

void boot_uart0_deinit(void) {
  while ((UART0->STATUS & UART_STATUS_TXIDLE) == 0u) {
  }
  UART0->CTRL = 0u;
  UART0->FIFO_CTRL = UART_FIFO_CTRL_RXRST | UART_FIFO_CTRL_TXRST;
  UART0->INTR_STATE = kUartAllIntrMask;
}

void boot_uart0_tx_byte(uint8_t byte) {
  while ((UART0->STATUS & UART_STATUS_TXFULL) != 0u) {
  }
  UART0->WDATA = byte;
}

void boot_uart0_tx(const uint8_t *data, size_t len) {
  if (data == NULL) {
    return;
  }
  for (size_t i = 0; i < len; ++i) {
    boot_uart0_tx_byte(data[i]);
  }
}

uint8_t boot_uart0_rx_byte(void) {
  while ((UART0->STATUS & UART_STATUS_RXEMPTY) != 0u) {
  }
  return (uint8_t)(UART0->RDATA & UART_RDATA_MASK);
}

void boot_uart0_rx(uint8_t *data, size_t len) {
  if (data == NULL) {
    return;
  }
  for (size_t i = 0; i < len; ++i) {
    data[i] = boot_uart0_rx_byte();
  }
}
