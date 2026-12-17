#ifndef CCCD_UART_REGS_H_
#define CCCD_UART_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define UART_PARAM_RX_FIFO_DEPTH (64u)
#define UART_PARAM_TX_FIFO_DEPTH (32u)

typedef struct {
  __IO uint32_t INTR_STATE;   /* 0x00: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;  /* 0x04: Interrupt enable */
  __O  uint32_t INTR_TEST;    /* 0x08: Interrupt test */
  __O  uint32_t ALERT_TEST;   /* 0x0C: Alert test */
  __IO uint32_t CTRL;         /* 0x10: Control register */
  __I  uint32_t STATUS;       /* 0x14: Live status register */
  __I  uint32_t RDATA;        /* 0x18: Read data register */
  __O  uint32_t WDATA;        /* 0x1C: Write data register */
  __IO uint32_t FIFO_CTRL;    /* 0x20: FIFO control register */
  __I  uint32_t FIFO_STATUS;  /* 0x24: FIFO status register */
  __IO uint32_t OVRD;         /* 0x28: TX pin override control */
  __I  uint32_t VAL;          /* 0x2C: Oversampled RX values */
  __IO uint32_t TIMEOUT_CTRL; /* 0x30: RX timeout control */
} UART_TypeDef;

_Static_assert(__builtin_offsetof(UART_TypeDef, INTR_STATE)   == 0x00u, "UART INTR_STATE offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, INTR_ENABLE)  == 0x04u, "UART INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, INTR_TEST)    == 0x08u, "UART INTR_TEST offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, ALERT_TEST)   == 0x0Cu, "UART ALERT_TEST offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, CTRL)         == 0x10u, "UART CTRL offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, STATUS)       == 0x14u, "UART STATUS offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, RDATA)        == 0x18u, "UART RDATA offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, WDATA)        == 0x1Cu, "UART WDATA offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, FIFO_CTRL)    == 0x20u, "UART FIFO_CTRL offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, FIFO_STATUS)  == 0x24u, "UART FIFO_STATUS offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, OVRD)         == 0x28u, "UART OVRD offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, VAL)          == 0x2Cu, "UART VAL offset");
_Static_assert(__builtin_offsetof(UART_TypeDef, TIMEOUT_CTRL) == 0x30u, "UART TIMEOUT_CTRL offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define UART_INTR_TX_WATERMARK_BIT  (0u)
#define UART_INTR_RX_WATERMARK_BIT  (1u)
#define UART_INTR_TX_DONE_BIT       (2u)
#define UART_INTR_RX_OVERFLOW_BIT   (3u)
#define UART_INTR_RX_FRAME_ERR_BIT  (4u)
#define UART_INTR_RX_BREAK_ERR_BIT  (5u)
#define UART_INTR_RX_TIMEOUT_BIT    (6u)
#define UART_INTR_RX_PARITY_ERR_BIT (7u)
#define UART_INTR_TX_EMPTY_BIT      (8u)

/* CTRL register */
#define UART_CTRL_RESVAL            (0x0u)
#define UART_CTRL_TX_BIT            (0u)
#define UART_CTRL_RX_BIT            (1u)
#define UART_CTRL_NF_BIT            (2u)
#define UART_CTRL_SLPBK_BIT         (4u)
#define UART_CTRL_LLPBK_BIT         (5u)
#define UART_CTRL_PARITY_EN_BIT     (6u)
#define UART_CTRL_PARITY_ODD_BIT    (7u)
#define UART_CTRL_RXBLVL_MASK       (0x3u)
#define UART_CTRL_RXBLVL_SHIFT      (8u)
#define UART_CTRL_RXBLVL_BREAK2     (0x0u)
#define UART_CTRL_RXBLVL_BREAK4     (0x1u)
#define UART_CTRL_RXBLVL_BREAK8     (0x2u)
#define UART_CTRL_RXBLVL_BREAK16    (0x3u)
#define UART_CTRL_NCO_MASK          (0xFFFFu)
#define UART_CTRL_NCO_SHIFT         (16u)

/* STATUS register */
#define UART_STATUS_RESVAL          (0x3Cu)
#define UART_STATUS_TXFULL_BIT      (0u)
#define UART_STATUS_RXFULL_BIT      (1u)
#define UART_STATUS_TXEMPTY_BIT     (2u)
#define UART_STATUS_TXIDLE_BIT      (3u)
#define UART_STATUS_RXIDLE_BIT      (4u)
#define UART_STATUS_RXEMPTY_BIT     (5u)

/* RDATA / WDATA masks */
#define UART_RDATA_MASK             (0xFFu)
#define UART_WDATA_MASK             (0xFFu)

/* FIFO_CTRL register */
#define UART_FIFO_CTRL_RESVAL       (0x0u)
#define UART_FIFO_CTRL_RXRST_BIT    (0u)
#define UART_FIFO_CTRL_TXRST_BIT    (1u)
#define UART_FIFO_CTRL_RXILVL_MASK  (0x7u)
#define UART_FIFO_CTRL_RXILVL_SHIFT (2u)
#define UART_FIFO_CTRL_TXILVL_MASK  (0x7u)
#define UART_FIFO_CTRL_TXILVL_SHIFT (5u)

/* FIFO_STATUS register */
#define UART_FIFO_STATUS_TXLVL_MASK  (0xFFu)
#define UART_FIFO_STATUS_TXLVL_SHIFT (0u)
#define UART_FIFO_STATUS_RXLVL_MASK  (0xFFu)
#define UART_FIFO_STATUS_RXLVL_SHIFT (16u)

/* OVRD register */
#define UART_OVRD_TXEN_BIT          (0u)
#define UART_OVRD_TXVAL_BIT         (1u)

/* TIMEOUT_CTRL register */
#define UART_TIMEOUT_CTRL_VAL_MASK  (0xFFFFFFu)
#define UART_TIMEOUT_CTRL_VAL_SHIFT (0u)
#define UART_TIMEOUT_CTRL_EN_BIT    (31u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_UART_REGS_H_ */
