#ifndef CCCD_ISO7816_REGS_H_
#define CCCD_ISO7816_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define ISO7816_FIFO_DEPTH (8u)

typedef struct {
  __I uint32_t STATUS;  /* 0x00: Contact session & FIFO status */
  __I uint32_t RX_DATA; /* 0x04: Received byte FIFO pop */
  __O uint32_t TX_DATA; /* 0x08: Transmit byte FIFO push */
} ISO7816_TypeDef;

_Static_assert(__builtin_offsetof(ISO7816_TypeDef, STATUS)  == 0x00u, "ISO7816 STATUS offset");
_Static_assert(__builtin_offsetof(ISO7816_TypeDef, RX_DATA) == 0x04u, "ISO7816 RX_DATA offset");
_Static_assert(__builtin_offsetof(ISO7816_TypeDef, TX_DATA) == 0x08u, "ISO7816 TX_DATA offset");

/* STATUS register */
#define ISO7816_STATUS_SESSION_ACTIVE_BIT (0u)
#define ISO7816_STATUS_ATR_DONE_BIT       (1u)
#define ISO7816_STATUS_RX_READY_BIT       (2u)
#define ISO7816_STATUS_TX_READY_BIT       (3u)
#define ISO7816_STATUS_RX_OVERRUN_BIT     (4u)

/* RX_DATA register */
#define ISO7816_RX_DATA_BYTE_MASK  (0xFFu)
#define ISO7816_RX_DATA_BYTE_SHIFT (0u)
#define ISO7816_RX_DATA_ERROR_BIT  (8u)
#define ISO7816_RX_DATA_VALID_BIT  (31u)

/* TX_DATA register */
#define ISO7816_TX_DATA_BYTE_MASK  (0xFFu)
#define ISO7816_TX_DATA_BYTE_SHIFT (0u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_ISO7816_REGS_H_ */
