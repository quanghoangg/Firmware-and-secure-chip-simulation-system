#ifndef CCCD_KMAC_REGS_H_
#define CCCD_KMAC_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define KMAC_PARAM_NUM_WORDS_KEY     (16u)
#define KMAC_PARAM_NUM_WORDS_PREFIX  (11u)
#define KMAC_STATE_SIZE_WORDS        (128u)
#define KMAC_STATE_SIZE_BYTES        (512u)
#define KMAC_STATE_SHARE_WORDS       (64u)
#define KMAC_MSG_FIFO_SIZE_WORDS     (512u)
#define KMAC_MSG_FIFO_SIZE_BYTES     (2048u)

typedef struct {
  __IO uint32_t INTR_STATE;               /* 0x000: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;              /* 0x004: Interrupt enable */
  __O  uint32_t INTR_TEST;                /* 0x008: Interrupt test */
  __O  uint32_t ALERT_TEST;               /* 0x00C: Alert test */
  __I  uint32_t CFG_REGWEN;               /* 0x010: CFG_SHADOWED write enable */
  __IO uint32_t CFG_SHADOWED;             /* 0x014: Configuration (shadowed) */
  __O  uint32_t CMD;                      /* 0x018: Command register */
  __I  uint32_t STATUS;                   /* 0x01C: Status register */
  __IO uint32_t ENTROPY_CFG_LOCK;         /* 0x020: Entropy config software lock */
  __I  uint32_t ENTROPY_CFG_REGWEN;       /* 0x024: Entropy config write enable */
  __IO uint32_t ENTROPY_CFG_SHADOWED;     /* 0x028: Entropy config (shadowed) */
  __O  uint32_t ENTROPY_SEED;             /* 0x02C: Entropy seed */
  __I  uint32_t ENTROPY_REFRESH_HASH_CNT; /* 0x030: Entropy refresh hash counter */
  __O  uint32_t KEY_SHARE0[16];           /* 0x034..0x070: Secret key share 0 */
  __O  uint32_t KEY_SHARE1[16];           /* 0x074..0x0B0: Secret key share 1 */
  __O  uint32_t KEY_LEN;                  /* 0x0B4: Secret key length */
  __IO uint32_t PREFIX[11];               /* 0x0B8..0x0E0: cSHAKE prefix */
  __I  uint32_t ERR_CODE;                 /* 0x0E4: Error code */
  uint32_t      RESERVED0[198];           /* 0x0E8..0x3FC: Reserved */
  __I  uint32_t STATE[128];               /* 0x400..0x5FF: Keccak state (share0: [0..63], share1: [64..127]) */
  uint32_t      RESERVED1[128];           /* 0x600..0x7FC: Reserved */
  union {
    __O uint32_t MSG_FIFO[512];           /* 0x800..0xFFF: Message FIFO (32-bit writes) */
    __O uint8_t  MSG_FIFO_BYTE[2048];     /* 0x800..0xFFF: Message FIFO (8-bit writes) */
  };
} KMAC_TypeDef;

_Static_assert(__builtin_offsetof(KMAC_TypeDef, INTR_STATE)               == 0x000u, "KMAC INTR_STATE offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, INTR_ENABLE)              == 0x004u, "KMAC INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, INTR_TEST)                == 0x008u, "KMAC INTR_TEST offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ALERT_TEST)               == 0x00Cu, "KMAC ALERT_TEST offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, CFG_REGWEN)               == 0x010u, "KMAC CFG_REGWEN offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, CFG_SHADOWED)             == 0x014u, "KMAC CFG_SHADOWED offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, CMD)                      == 0x018u, "KMAC CMD offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, STATUS)                   == 0x01Cu, "KMAC STATUS offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ENTROPY_CFG_LOCK)         == 0x020u, "KMAC ENTROPY_CFG_LOCK offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ENTROPY_CFG_REGWEN)       == 0x024u, "KMAC ENTROPY_CFG_REGWEN offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ENTROPY_CFG_SHADOWED)     == 0x028u, "KMAC ENTROPY_CFG_SHADOWED offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ENTROPY_SEED)             == 0x02Cu, "KMAC ENTROPY_SEED offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ENTROPY_REFRESH_HASH_CNT) == 0x030u, "KMAC ENTROPY_REFRESH_HASH_CNT offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, KEY_SHARE0)               == 0x034u, "KMAC KEY_SHARE0 offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, KEY_SHARE1)               == 0x074u, "KMAC KEY_SHARE1 offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, KEY_LEN)                  == 0x0B4u, "KMAC KEY_LEN offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, PREFIX)                   == 0x0B8u, "KMAC PREFIX offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, ERR_CODE)                 == 0x0E4u, "KMAC ERR_CODE offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, STATE)                    == 0x400u, "KMAC STATE offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, MSG_FIFO)                 == 0x800u, "KMAC MSG_FIFO offset");
_Static_assert(__builtin_offsetof(KMAC_TypeDef, MSG_FIFO_BYTE)            == 0x800u, "KMAC MSG_FIFO_BYTE offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define KMAC_INTR_KMAC_DONE_BIT  (0u)
#define KMAC_INTR_FIFO_EMPTY_BIT (1u)
#define KMAC_INTR_KMAC_ERR_BIT   (2u)

/* CFG_SHADOWED register */
#define KMAC_CFG_SHADOWED_RESVAL                         (0x0u)
#define KMAC_CFG_SHADOWED_KMAC_EN_BIT                    (0u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_MASK                 (0x7u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_SHIFT                (1u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_L128                 (0x0u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_L224                 (0x1u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_L256                 (0x2u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_L384                 (0x3u)
#define KMAC_CFG_SHADOWED_KSTRENGTH_L512                 (0x4u)
#define KMAC_CFG_SHADOWED_MODE_MASK                      (0x3u)
#define KMAC_CFG_SHADOWED_MODE_SHIFT                     (4u)
#define KMAC_CFG_SHADOWED_MODE_SHA3                      (0x0u)
#define KMAC_CFG_SHADOWED_MODE_SHAKE                     (0x2u)
#define KMAC_CFG_SHADOWED_MODE_CSHAKE                    (0x3u)
#define KMAC_CFG_SHADOWED_MSG_ENDIANNESS_BIT             (8u)
#define KMAC_CFG_SHADOWED_STATE_ENDIANNESS_BIT           (9u)
#define KMAC_CFG_SHADOWED_SIDELOAD_BIT                   (12u)
#define KMAC_CFG_SHADOWED_ENTROPY_FAST_PROCESS_BIT       (19u)
#define KMAC_CFG_SHADOWED_MSG_MASK_BIT                   (20u)
#define KMAC_CFG_SHADOWED_EN_UNSUPPORTED_MODESTRENGTH_BIT (26u)

/* CMD register */
#define KMAC_CMD_CMD_MASK          (0x3Fu)
#define KMAC_CMD_CMD_SHIFT         (0u)
#define KMAC_CMD_VALUE_START       (0x07u)
#define KMAC_CMD_VALUE_PROCESS     (0x32u)
#define KMAC_CMD_VALUE_RUN         (0x2Eu)
#define KMAC_CMD_VALUE_DONE        (0x35u)
#define KMAC_CMD_VALUE_STOP        (0x1Cu)
#define KMAC_CMD_VALUE_STATE_WRITE (0x1Bu)
#define KMAC_CMD_VALUE_CONTINUE    (0x29u)
#define KMAC_CMD_ENTROPY_REQ_BIT   (8u)
#define KMAC_CMD_HASH_CNT_CLR_BIT  (9u)
#define KMAC_CMD_ERR_PROCESSED_BIT (10u)

/* STATUS register */
#define KMAC_STATUS_RESVAL                       (0x4001u)
#define KMAC_STATUS_SHA3_IDLE_BIT                (0u)
#define KMAC_STATUS_SHA3_ABSORB_BIT              (1u)
#define KMAC_STATUS_SHA3_SQUEEZE_BIT             (2u)
#define KMAC_STATUS_SHA3_STOPPED_BIT             (3u)
#define KMAC_STATUS_STATE_WRITE_BIT              (4u)
#define KMAC_STATUS_FIFO_DEPTH_MASK              (0x1Fu)
#define KMAC_STATUS_FIFO_DEPTH_SHIFT             (8u)
#define KMAC_STATUS_FIFO_EMPTY_BIT               (14u)
#define KMAC_STATUS_FIFO_FULL_BIT                (15u)
#define KMAC_STATUS_ENTROPY_READY_BIT            (20u)
#define KMAC_STATUS_ENTROPY_RESEEDING_BIT        (21u)
#define KMAC_STATUS_ALERT_FATAL_FAULT_BIT        (28u)
#define KMAC_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT (29u)

/* ENTROPY_CFG_SHADOWED register */
#define KMAC_ENTROPY_CFG_SHADOWED_RESVAL                     (0x1u)
#define KMAC_ENTROPY_CFG_SHADOWED_ENTROPY_BOOT_MODE_BIT      (0u)
#define KMAC_ENTROPY_CFG_SHADOWED_ENTROPY_MODE_BIT           (1u)
#define KMAC_ENTROPY_CFG_SHADOWED_ENTROPY_MODE_EDN           (0x0u)
#define KMAC_ENTROPY_CFG_SHADOWED_ENTROPY_MODE_SW            (0x1u)
#define KMAC_ENTROPY_CFG_SHADOWED_IGNORE_CMD_ENTROPY_REQ_BIT (2u)
#define KMAC_ENTROPY_CFG_SHADOWED_REFRESH_THRESHOLD_MASK     (0x3FFu)
#define KMAC_ENTROPY_CFG_SHADOWED_REFRESH_THRESHOLD_SHIFT    (16u)

/* KEY_LEN register */
#define KMAC_KEY_LEN_MASK    (0x7u)
#define KMAC_KEY_LEN_SHIFT   (0u)
#define KMAC_KEY_LEN_KEY128  (0x0u)
#define KMAC_KEY_LEN_KEY192  (0x1u)
#define KMAC_KEY_LEN_KEY256  (0x2u)
#define KMAC_KEY_LEN_KEY384  (0x3u)
#define KMAC_KEY_LEN_KEY512  (0x4u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_KMAC_REGS_H_ */
