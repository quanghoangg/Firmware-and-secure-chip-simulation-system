#ifndef CCCD_UART_REGS_H_
#define CCCD_UART_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __IO uint32_t INTR_STATE;   /* 0x00: Interrupt State */
  __IO uint32_t INTR_ENABLE;  /* 0x04: Interrupt Enable */
  __O  uint32_t INTR_TEST;    /* 0x08: Interrupt Test */
  __O  uint32_t ALERT_TEST;   /* 0x0C: Alert Test */
  __IO uint32_t CTRL;         /* 0x10: UART Control */
  __I  uint32_t STATUS;       /* 0x14: UART Live Status */
  __I  uint32_t RDATA;        /* 0x18: UART Read Data */
  __O  uint32_t WDATA;        /* 0x1C: UART Write Data */
  __IO uint32_t FIFO_CTRL;    /* 0x20: UART FIFO Control */
  __I  uint32_t FIFO_STATUS;  /* 0x24: UART FIFO Status */
  __IO uint32_t OVRD;         /* 0x28: TX Pin Override Control */
  __I  uint32_t VAL;          /* 0x2C: UART Oversampled Values */
  __IO uint32_t TIMEOUT_CTRL; /* 0x30: UART RX Timeout Control */
} CCCD_UART_TypeDef;

_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, INTR_STATE)   == 0x00u, "UART INTR_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, INTR_ENABLE)  == 0x04u, "UART INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, INTR_TEST)    == 0x08u, "UART INTR_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, ALERT_TEST)   == 0x0Cu, "UART ALERT_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, CTRL)         == 0x10u, "UART CTRL offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, STATUS)       == 0x14u, "UART STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, RDATA)        == 0x18u, "UART RDATA offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, WDATA)        == 0x1Cu, "UART WDATA offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, FIFO_CTRL)    == 0x20u, "UART FIFO_CTRL offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, FIFO_STATUS)  == 0x24u, "UART FIFO_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, OVRD)         == 0x28u, "UART OVRD offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, VAL)          == 0x2Cu, "UART VAL offset");
_Static_assert(__builtin_offsetof(CCCD_UART_TypeDef, TIMEOUT_CTRL) == 0x30u, "UART TIMEOUT_CTRL offset");

/* Hardware parameters */
#define UART_PARAM_RX_FIFO_DEPTH (64u)
#define UART_PARAM_TX_FIFO_DEPTH (32u)

/* INTR_STATE / INTR_ENABLE / INTR_TEST bits */
#define UART_INTR_STATE_RESVAL   (0x101u)
#define UART_INTR_TX_WATERMARK   CCCD_BIT(0u)
#define UART_INTR_RX_WATERMARK   CCCD_BIT(1u)
#define UART_INTR_TX_DONE        CCCD_BIT(2u)
#define UART_INTR_RX_OVERFLOW    CCCD_BIT(3u)
#define UART_INTR_RX_FRAME_ERR   CCCD_BIT(4u)
#define UART_INTR_RX_BREAK_ERR   CCCD_BIT(5u)
#define UART_INTR_RX_TIMEOUT     CCCD_BIT(6u)
#define UART_INTR_RX_PARITY_ERR  CCCD_BIT(7u)
#define UART_INTR_TX_EMPTY       CCCD_BIT(8u)

/* CTRL register */
#define UART_CTRL_RESVAL         (0x0u)
#define UART_CTRL_TX             CCCD_BIT(0u)
#define UART_CTRL_RX             CCCD_BIT(1u)
#define UART_CTRL_NF             CCCD_BIT(2u)
#define UART_CTRL_SLPBK          CCCD_BIT(4u)
#define UART_CTRL_LLPBK          CCCD_BIT(5u)
#define UART_CTRL_PARITY_EN      CCCD_BIT(6u)
#define UART_CTRL_PARITY_ODD     CCCD_BIT(7u)
#define UART_CTRL_RXBLVL_POS     (8u)
#define UART_CTRL_RXBLVL_MASK    (0x3u)
#define UART_CTRL_NCO_POS        (16u)
#define UART_CTRL_NCO_MASK       (0xFFFFu)

/* STATUS register */
#define UART_STATUS_RESVAL       (0x3Cu)
#define UART_STATUS_TXFULL       CCCD_BIT(0u)
#define UART_STATUS_RXFULL       CCCD_BIT(1u)
#define UART_STATUS_TXEMPTY      CCCD_BIT(2u)
#define UART_STATUS_TXIDLE       CCCD_BIT(3u)
#define UART_STATUS_RXIDLE       CCCD_BIT(4u)
#define UART_STATUS_RXEMPTY      CCCD_BIT(5u)

/* RDATA / WDATA registers */
#define UART_RDATA_MASK          (0xFFu)
#define UART_WDATA_MASK          (0xFFu)

/* FIFO_CTRL register */
#define UART_FIFO_CTRL_RESVAL    (0x0u)
#define UART_FIFO_CTRL_RXRST     CCCD_BIT(0u)
#define UART_FIFO_CTRL_TXRST     CCCD_BIT(1u)
#define UART_FIFO_CTRL_RXILVL_POS  (2u)
#define UART_FIFO_CTRL_RXILVL_MASK (0x7u)
#define UART_FIFO_CTRL_TXILVL_POS  (5u)
#define UART_FIFO_CTRL_TXILVL_MASK (0x7u)

/* FIFO_STATUS register */
#define UART_FIFO_STATUS_TXLVL_POS  (0u)
#define UART_FIFO_STATUS_TXLVL_MASK (0xFFu)
#define UART_FIFO_STATUS_RXLVL_POS  (16u)
#define UART_FIFO_STATUS_RXLVL_MASK (0xFFu)

/* OVRD register */
#define UART_OVRD_TXEN           CCCD_BIT(0u)
#define UART_OVRD_TXVAL          CCCD_BIT(1u)

/* TIMEOUT_CTRL register */
#define UART_TIMEOUT_CTRL_VAL_POS  (0u)
#define UART_TIMEOUT_CTRL_VAL_MASK (0xFFFFFFu)
#define UART_TIMEOUT_CTRL_EN       CCCD_BIT(31u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_UART_REGS_H_ */
