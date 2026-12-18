#ifndef CCCD_ISO14443_REGS_H_
#define CCCD_ISO14443_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define ISO14443_FIFO_DEPTH (128u)

typedef struct {
  __IO uint32_t CTRL;       /* 0x000: Control register */
  __I  uint32_t STATUS;     /* 0x004: Session, Layer 3 FSM & FIFO status */
  __IO uint32_t ATQA;       /* 0x008: ATQA response (16-bit) */
  __IO uint32_t SAK;        /* 0x00C: Final SAK response (8-bit) */
  __IO uint32_t UID0;       /* 0x010: UID bytes 0..3 (LSB = byte 0) */
  __IO uint32_t UID1;       /* 0x014: UID bytes 4..6 (LSB = byte 4, for 7-byte UID) */
  __I  uint32_t RX_INFO;    /* 0x018: Received frame length and trailing bit count */
  __I  uint32_t RX_DATA;    /* 0x01C: Received byte FIFO pop */
  __O  uint32_t TX_DATA;    /* 0x020: Transmit byte FIFO push */
  __O  uint32_t TX_CMD;     /* 0x024: Transmit command */
  __I  uint32_t FDT_CYCLES; /* 0x028: RF clock cycles elapsed since last RX EOF */
} ISO14443_TypeDef;

_Static_assert(__builtin_offsetof(ISO14443_TypeDef, CTRL)       == 0x000u, "ISO14443 CTRL offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, STATUS)     == 0x004u, "ISO14443 STATUS offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, ATQA)       == 0x008u, "ISO14443 ATQA offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, SAK)        == 0x00Cu, "ISO14443 SAK offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, UID0)       == 0x010u, "ISO14443 UID0 offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, UID1)       == 0x014u, "ISO14443 UID1 offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, RX_INFO)    == 0x018u, "ISO14443 RX_INFO offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, RX_DATA)    == 0x01Cu, "ISO14443 RX_DATA offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, TX_DATA)    == 0x020u, "ISO14443 TX_DATA offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, TX_CMD)     == 0x024u, "ISO14443 TX_CMD offset");
_Static_assert(__builtin_offsetof(ISO14443_TypeDef, FDT_CYCLES) == 0x028u, "ISO14443 FDT_CYCLES offset");

/* CTRL register */
#define ISO14443_CTRL_ENABLE_BIT        (0u)
#define ISO14443_CTRL_AUTO_ANTICOLL_BIT (1u)
#define ISO14443_CTRL_AUTO_CRC_TX_BIT   (2u)
#define ISO14443_CTRL_UID_7BYTE_BIT     (3u)
#define ISO14443_CTRL_GO_HALT_BIT       (4u)
#define ISO14443_CTRL_CLEAR_RX_BIT      (5u)
#define ISO14443_CTRL_CLEAR_TX_BIT      (6u)
#define ISO14443_CTRL_CONFIG_MASK       (0x0Fu)

/* STATUS register */
#define ISO14443_STATUS_FIELD_ON_BIT       (0u)
#define ISO14443_STATUS_STATE_MASK         (0x7u)
#define ISO14443_STATUS_STATE_SHIFT        (1u)
#define ISO14443_STATUS_RX_FRAME_READY_BIT (4u)
#define ISO14443_STATUS_RX_CRC_OK_BIT      (5u)
#define ISO14443_STATUS_RX_PARITY_ERR_BIT  (6u)
#define ISO14443_STATUS_RX_OVERRUN_BIT     (7u)
#define ISO14443_STATUS_TX_BUSY_BIT        (8u)
#define ISO14443_STATUS_TX_READY_BIT       (9u)
#define ISO14443_STATUS_RX_VALID_BIT       (10u)
#define ISO14443_STATUS_ACTIVE_BIT         (11u)

/* Layer 3 FSM state encodings (STATUS.STATE) */
#define ISO14443_STATE_POWER_OFF   (0u)
#define ISO14443_STATE_IDLE        (1u)
#define ISO14443_STATE_READY1      (2u)
#define ISO14443_STATE_READY2      (3u)
#define ISO14443_STATE_ACTIVE      (4u)
#define ISO14443_STATE_HALT        (5u)
#define ISO14443_STATE_READY1_STAR (6u)
#define ISO14443_STATE_READY2_STAR (7u)

/* ATQA register */
#define ISO14443_ATQA_MASK  (0xFFFFu)
#define ISO14443_ATQA_SHIFT (0u)

/* SAK register */
#define ISO14443_SAK_MASK  (0xFFu)
#define ISO14443_SAK_SHIFT (0u)

/* UID1 register */
#define ISO14443_UID1_MASK  (0xFFFFFFu)
#define ISO14443_UID1_SHIFT (0u)

/* RX_INFO register */
#define ISO14443_RX_INFO_LEN_MASK        (0xFFFFu)
#define ISO14443_RX_INFO_LEN_SHIFT       (0u)
#define ISO14443_RX_INFO_LAST_BITS_MASK  (0xFFu)
#define ISO14443_RX_INFO_LAST_BITS_SHIFT (16u)

/* RX_DATA register */
#define ISO14443_RX_DATA_BYTE_MASK  (0xFFu)
#define ISO14443_RX_DATA_BYTE_SHIFT (0u)
#define ISO14443_RX_DATA_VALID_BIT  (31u)

/* TX_DATA register */
#define ISO14443_TX_DATA_BYTE_MASK  (0xFFu)
#define ISO14443_TX_DATA_BYTE_SHIFT (0u)

/* TX_CMD register */
#define ISO14443_TX_CMD_START_BIT         (0u)
#define ISO14443_TX_CMD_HALT_AFTER_TX_BIT (1u)
#define ISO14443_TX_CMD_FDT_MIN_N_MASK    (0xFFu)
#define ISO14443_TX_CMD_FDT_MIN_N_SHIFT   (8u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_ISO14443_REGS_H_ */
