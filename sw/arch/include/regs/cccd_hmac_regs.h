#ifndef CCCD_HMAC_REGS_H_
#define CCCD_HMAC_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define HMAC_PARAM_NUM_DIGEST_WORDS (16u)
#define HMAC_PARAM_NUM_KEY_WORDS    (32u)
#define HMAC_MSG_FIFO_SIZE_WORDS    (1024u)
#define HMAC_MSG_FIFO_SIZE_BYTES    (4096u)

typedef struct {
  __IO uint32_t INTR_STATE;        /* 0x000: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;       /* 0x004: Interrupt enable */
  __O  uint32_t INTR_TEST;         /* 0x008: Interrupt test */
  __O  uint32_t ALERT_TEST;        /* 0x00C: Alert test */
  __IO uint32_t CFG;               /* 0x010: Configuration register */
  __IO uint32_t CMD;               /* 0x014: Command register */
  __I  uint32_t STATUS;            /* 0x018: Status register */
  __I  uint32_t ERR_CODE;          /* 0x01C: Error code */
  __O  uint32_t WIPE_SECRET;       /* 0x020: Clear internal secret registers */
  __O  uint32_t KEY[32];           /* 0x024..0x0A0: Secret key words */
  __IO uint32_t DIGEST[16];        /* 0x0A4..0x0E0: Digest output words */
  __IO uint32_t MSG_LENGTH_LOWER;  /* 0x0E4: Message bit length [31:0] */
  __IO uint32_t MSG_LENGTH_UPPER;  /* 0x0E8: Message bit length [63:32] */
  uint32_t      RESERVED0[965];    /* 0x0EC..0xFFC: Reserved */
  union {
    __O uint32_t MSG_FIFO[1024];     /* 0x1000..0x1FFF: Message FIFO (32-bit writes) */
    __O uint8_t  MSG_FIFO_BYTE[4096]; /* 0x1000..0x1FFF: Message FIFO (8-bit writes) */
  };
} HMAC_TypeDef;

_Static_assert(__builtin_offsetof(HMAC_TypeDef, INTR_STATE)       == 0x000u, "HMAC INTR_STATE offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, INTR_ENABLE)      == 0x004u, "HMAC INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, INTR_TEST)        == 0x008u, "HMAC INTR_TEST offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, ALERT_TEST)       == 0x00Cu, "HMAC ALERT_TEST offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, CFG)              == 0x010u, "HMAC CFG offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, CMD)              == 0x014u, "HMAC CMD offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, STATUS)           == 0x018u, "HMAC STATUS offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, ERR_CODE)         == 0x01Cu, "HMAC ERR_CODE offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, WIPE_SECRET)      == 0x020u, "HMAC WIPE_SECRET offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, KEY)              == 0x024u, "HMAC KEY offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, DIGEST)           == 0x0A4u, "HMAC DIGEST offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, MSG_LENGTH_LOWER) == 0x0E4u, "HMAC MSG_LENGTH_LOWER offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, MSG_LENGTH_UPPER) == 0x0E8u, "HMAC MSG_LENGTH_UPPER offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, MSG_FIFO)         == 0x1000u, "HMAC MSG_FIFO offset");
_Static_assert(__builtin_offsetof(HMAC_TypeDef, MSG_FIFO_BYTE)    == 0x1000u, "HMAC MSG_FIFO_BYTE offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define HMAC_INTR_HMAC_DONE_BIT  (0u)
#define HMAC_INTR_FIFO_EMPTY_BIT (1u)
#define HMAC_INTR_HMAC_ERR_BIT   (2u)

/* CFG register */
#define HMAC_CFG_RESVAL              (0x4100u)
#define HMAC_CFG_HMAC_EN_BIT         (0u)
#define HMAC_CFG_SHA_EN_BIT          (1u)
#define HMAC_CFG_ENDIAN_SWAP_BIT     (2u)
#define HMAC_CFG_DIGEST_SWAP_BIT     (3u)
#define HMAC_CFG_KEY_SWAP_BIT        (4u)
#define HMAC_CFG_DIGEST_SIZE_MASK    (0xFu)
#define HMAC_CFG_DIGEST_SIZE_SHIFT   (5u)
#define HMAC_CFG_DIGEST_SIZE_SHA2_256  (0x1u)
#define HMAC_CFG_DIGEST_SIZE_SHA2_384  (0x2u)
#define HMAC_CFG_DIGEST_SIZE_SHA2_512  (0x4u)
#define HMAC_CFG_DIGEST_SIZE_SHA2_NONE (0x8u)
#define HMAC_CFG_KEY_LENGTH_MASK     (0x3Fu)
#define HMAC_CFG_KEY_LENGTH_SHIFT    (9u)
#define HMAC_CFG_KEY_LENGTH_128      (0x1u)
#define HMAC_CFG_KEY_LENGTH_256      (0x2u)
#define HMAC_CFG_KEY_LENGTH_384      (0x4u)
#define HMAC_CFG_KEY_LENGTH_512      (0x8u)
#define HMAC_CFG_KEY_LENGTH_1024     (0x10u)
#define HMAC_CFG_KEY_LENGTH_NONE     (0x20u)
#define HMAC_CFG_SIDELOAD_BIT        (15u)

/* CMD register */
#define HMAC_CMD_HASH_START_BIT      (0u)
#define HMAC_CMD_HASH_PROCESS_BIT    (1u)
#define HMAC_CMD_HASH_STOP_BIT       (2u)
#define HMAC_CMD_HASH_CONTINUE_BIT   (3u)

/* STATUS register */
#define HMAC_STATUS_RESVAL           (0x3u)
#define HMAC_STATUS_HMAC_IDLE_BIT    (0u)
#define HMAC_STATUS_FIFO_EMPTY_BIT   (1u)
#define HMAC_STATUS_FIFO_FULL_BIT    (2u)
#define HMAC_STATUS_FIFO_DEPTH_MASK  (0x3Fu)
#define HMAC_STATUS_FIFO_DEPTH_SHIFT (4u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_HMAC_REGS_H_ */
