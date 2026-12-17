#ifndef CCCD_HMAC_REGS_H_
#define CCCD_HMAC_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __IO uint32_t INTR_STATE;       /* 0x000: Interrupt State */
  __IO uint32_t INTR_ENABLE;      /* 0x004: Interrupt Enable */
  __O  uint32_t INTR_TEST;        /* 0x008: Interrupt Test */
  __O  uint32_t ALERT_TEST;       /* 0x00C: Alert Test */
  __IO uint32_t CFG;              /* 0x010: HMAC Configuration */
  __IO uint32_t CMD;              /* 0x014: HMAC Command */
  __I  uint32_t STATUS;           /* 0x018: HMAC Status */
  __I  uint32_t ERR_CODE;         /* 0x01C: HMAC Error Code */
  __O  uint32_t WIPE_SECRET;      /* 0x020: Clear Secret Registers */
  __O  uint32_t KEY[32];          /* 0x024..0x0A0: HMAC Secret Key */
  __IO uint32_t DIGEST[16];       /* 0x0A4..0x0E0: Digest Output */
  __IO uint32_t MSG_LENGTH_LOWER; /* 0x0E4: Message Length [31:0] */
  __IO uint32_t MSG_LENGTH_UPPER; /* 0x0E8: Message Length [63:32] */
  uint32_t      RESERVED0[965];   /* 0x0EC..0xFFC: Reserved */
  union {
    __O uint32_t MSG_FIFO[1024];      /* 0x1000..0x1FFC: Message FIFO (32-bit) */
    __O uint8_t  MSG_FIFO_BYTE[4096]; /* 0x1000..0x1FFF: Message FIFO (8-bit) */
  };
} CCCD_HMAC_TypeDef;

_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, INTR_STATE)       == 0x000u, "HMAC INTR_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, INTR_ENABLE)      == 0x004u, "HMAC INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, INTR_TEST)        == 0x008u, "HMAC INTR_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, ALERT_TEST)       == 0x00Cu, "HMAC ALERT_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, CFG)              == 0x010u, "HMAC CFG offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, CMD)              == 0x014u, "HMAC CMD offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, STATUS)           == 0x018u, "HMAC STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, ERR_CODE)         == 0x01Cu, "HMAC ERR_CODE offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, WIPE_SECRET)      == 0x020u, "HMAC WIPE_SECRET offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, KEY)              == 0x024u, "HMAC KEY offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, DIGEST)           == 0x0A4u, "HMAC DIGEST offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, MSG_LENGTH_LOWER) == 0x0E4u, "HMAC MSG_LENGTH_LOWER offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, MSG_LENGTH_UPPER) == 0x0E8u, "HMAC MSG_LENGTH_UPPER offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, MSG_FIFO)         == 0x1000u, "HMAC MSG_FIFO offset");
_Static_assert(__builtin_offsetof(CCCD_HMAC_TypeDef, MSG_FIFO_BYTE)    == 0x1000u, "HMAC MSG_FIFO_BYTE offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bits */
#define HMAC_INTR_STATE_RESVAL        (0x0u)
#define HMAC_INTR_HMAC_DONE           CCCD_BIT(0u)
#define HMAC_INTR_FIFO_EMPTY          CCCD_BIT(1u)
#define HMAC_INTR_HMAC_ERR            CCCD_BIT(2u)

/* CFG register */
#define HMAC_CFG_RESVAL               (0x4100u)
#define HMAC_CFG_HMAC_EN              CCCD_BIT(0u)
#define HMAC_CFG_SHA_EN               CCCD_BIT(1u)
#define HMAC_CFG_ENDIAN_SWAP          CCCD_BIT(2u)
#define HMAC_CFG_DIGEST_SWAP          CCCD_BIT(3u)
#define HMAC_CFG_KEY_SWAP             CCCD_BIT(4u)
#define HMAC_CFG_DIGEST_SIZE_POS      (5u)
#define HMAC_CFG_DIGEST_SIZE_MASK     (0xFu)
#define HMAC_CFG_DIGEST_SIZE_SHA2_256 (0x1u)
#define HMAC_CFG_DIGEST_SIZE_SHA2_384 (0x2u)
#define HMAC_CFG_DIGEST_SIZE_SHA2_512 (0x4u)
#define HMAC_CFG_DIGEST_SIZE_NONE     (0x8u)
#define HMAC_CFG_KEY_LENGTH_POS       (9u)
#define HMAC_CFG_KEY_LENGTH_MASK      (0x3Fu)
#define HMAC_CFG_SIDELOAD             CCCD_BIT(15u)

/* CMD register */
#define HMAC_CMD_RESVAL               (0x0u)
#define HMAC_CMD_HASH_START           CCCD_BIT(0u)
#define HMAC_CMD_HASH_PROCESS         CCCD_BIT(1u)
#define HMAC_CMD_HASH_STOP            CCCD_BIT(2u)
#define HMAC_CMD_HASH_CONTINUE        CCCD_BIT(3u)

/* STATUS register */
#define HMAC_STATUS_RESVAL            (0x3u)
#define HMAC_STATUS_HMAC_IDLE         CCCD_BIT(0u)
#define HMAC_STATUS_FIFO_EMPTY        CCCD_BIT(1u)
#define HMAC_STATUS_FIFO_FULL         CCCD_BIT(2u)
#define HMAC_STATUS_FIFO_DEPTH_POS    (4u)
#define HMAC_STATUS_FIFO_DEPTH_MASK   (0x3Fu)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_HMAC_REGS_H_ */
