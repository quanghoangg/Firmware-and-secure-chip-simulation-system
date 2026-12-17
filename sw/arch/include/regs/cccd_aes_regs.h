#ifndef CCCD_AES_REGS_H_
#define CCCD_AES_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define AES_PARAM_NUM_REGS_KEY  (8u)
#define AES_PARAM_NUM_REGS_IV   (4u)
#define AES_PARAM_NUM_REGS_DATA (4u)

typedef struct {
  __O  uint32_t ALERT_TEST;        /* 0x00: Alert test */
  __O  uint32_t KEY_SHARE0[8];     /* 0x04..0x20: Initial key share 0 */
  __O  uint32_t KEY_SHARE1[8];     /* 0x24..0x40: Initial key share 1 */
  __IO uint32_t IV[4];             /* 0x44..0x50: Initialization vector */
  __O  uint32_t DATA_IN[4];        /* 0x54..0x60: Input data block */
  __I  uint32_t DATA_OUT[4];       /* 0x64..0x70: Output data block */
  __IO uint32_t CTRL_SHADOWED;     /* 0x74: Control register (shadowed) */
  __IO uint32_t CTRL_AUX_SHADOWED; /* 0x78: Auxiliary control (shadowed) */
  __IO uint32_t CTRL_AUX_REGWEN;   /* 0x7C: Auxiliary control write enable */
  __O  uint32_t TRIGGER;           /* 0x80: Trigger register */
  __I  uint32_t STATUS;            /* 0x84: Status register */
  __IO uint32_t CTRL_GCM_SHADOWED; /* 0x88: GCM control register (shadowed) */
} AES_TypeDef;

_Static_assert(__builtin_offsetof(AES_TypeDef, ALERT_TEST)        == 0x00u, "AES ALERT_TEST offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, KEY_SHARE0)        == 0x04u, "AES KEY_SHARE0 offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, KEY_SHARE1)        == 0x24u, "AES KEY_SHARE1 offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, IV)                == 0x44u, "AES IV offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, DATA_IN)           == 0x54u, "AES DATA_IN offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, DATA_OUT)          == 0x64u, "AES DATA_OUT offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, CTRL_SHADOWED)     == 0x74u, "AES CTRL_SHADOWED offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, CTRL_AUX_SHADOWED) == 0x78u, "AES CTRL_AUX_SHADOWED offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, CTRL_AUX_REGWEN)   == 0x7Cu, "AES CTRL_AUX_REGWEN offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, TRIGGER)           == 0x80u, "AES TRIGGER offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, STATUS)            == 0x84u, "AES STATUS offset");
_Static_assert(__builtin_offsetof(AES_TypeDef, CTRL_GCM_SHADOWED) == 0x88u, "AES CTRL_GCM_SHADOWED offset");

/* CTRL_SHADOWED register */
#define AES_CTRL_SHADOWED_RESVAL                 (0x11FDu)
#define AES_CTRL_SHADOWED_OPERATION_MASK         (0x3u)
#define AES_CTRL_SHADOWED_OPERATION_SHIFT        (0u)
#define AES_CTRL_SHADOWED_OPERATION_ENC          (0x1u)
#define AES_CTRL_SHADOWED_OPERATION_DEC          (0x2u)

#define AES_CTRL_SHADOWED_MODE_MASK              (0x3Fu)
#define AES_CTRL_SHADOWED_MODE_SHIFT             (2u)
#define AES_CTRL_SHADOWED_MODE_ECB               (0x1u)
#define AES_CTRL_SHADOWED_MODE_CBC               (0x2u)
#define AES_CTRL_SHADOWED_MODE_CFB               (0x4u)
#define AES_CTRL_SHADOWED_MODE_OFB               (0x8u)
#define AES_CTRL_SHADOWED_MODE_CTR               (0x10u)
#define AES_CTRL_SHADOWED_MODE_GCM               (0x20u)
#define AES_CTRL_SHADOWED_MODE_NONE              (0x3Fu)

#define AES_CTRL_SHADOWED_KEY_LEN_MASK           (0x7u)
#define AES_CTRL_SHADOWED_KEY_LEN_SHIFT          (8u)
#define AES_CTRL_SHADOWED_KEY_LEN_128            (0x1u)
#define AES_CTRL_SHADOWED_KEY_LEN_192            (0x2u)
#define AES_CTRL_SHADOWED_KEY_LEN_256            (0x4u)

#define AES_CTRL_SHADOWED_SIDELOAD_BIT           (11u)

#define AES_CTRL_SHADOWED_PRNG_RESEED_RATE_MASK  (0x7u)
#define AES_CTRL_SHADOWED_PRNG_RESEED_RATE_SHIFT (12u)
#define AES_CTRL_SHADOWED_PRNG_RESEED_RATE_PER_1  (0x1u)
#define AES_CTRL_SHADOWED_PRNG_RESEED_RATE_PER_64 (0x2u)
#define AES_CTRL_SHADOWED_PRNG_RESEED_RATE_PER_8K (0x4u)

#define AES_CTRL_SHADOWED_MANUAL_OPERATION_BIT   (15u)

/* CTRL_AUX_SHADOWED register */
#define AES_CTRL_AUX_SHADOWED_RESVAL                     (0x1u)
#define AES_CTRL_AUX_SHADOWED_KEY_TOUCH_FORCES_RESEED_BIT (0u)
#define AES_CTRL_AUX_SHADOWED_FORCE_MASKS_BIT            (1u)
#define AES_CTRL_AUX_SHADOWED_KEEP_START_TRIGGER_HIGH_BIT (2u)

/* CTRL_AUX_REGWEN register */
#define AES_CTRL_AUX_REGWEN_RESVAL (0x1u)
#define AES_CTRL_AUX_REGWEN_BIT    (0u)

/* TRIGGER register */
#define AES_TRIGGER_RESVAL                   (0xEu)
#define AES_TRIGGER_START_BIT                (0u)
#define AES_TRIGGER_KEY_IV_DATA_IN_CLEAR_BIT (1u)
#define AES_TRIGGER_DATA_OUT_CLEAR_BIT       (2u)
#define AES_TRIGGER_PRNG_RESEED_BIT          (3u)

/* STATUS register */
#define AES_STATUS_IDLE_BIT                       (0u)
#define AES_STATUS_STALL_BIT                      (1u)
#define AES_STATUS_OUTPUT_LOST_BIT                (2u)
#define AES_STATUS_OUTPUT_VALID_BIT               (3u)
#define AES_STATUS_INPUT_READY_BIT                (4u)
#define AES_STATUS_ALERT_RECOV_CTRL_UPDATE_ERR_BIT (5u)
#define AES_STATUS_ALERT_FATAL_FAULT_BIT          (6u)

/* CTRL_GCM_SHADOWED register */
#define AES_CTRL_GCM_SHADOWED_RESVAL               (0x401u)
#define AES_CTRL_GCM_SHADOWED_PHASE_MASK           (0x3Fu)
#define AES_CTRL_GCM_SHADOWED_PHASE_SHIFT          (0u)
#define AES_CTRL_GCM_SHADOWED_PHASE_INIT           (0x1u)
#define AES_CTRL_GCM_SHADOWED_PHASE_RESTORE        (0x2u)
#define AES_CTRL_GCM_SHADOWED_PHASE_AAD            (0x4u)
#define AES_CTRL_GCM_SHADOWED_PHASE_TEXT           (0x8u)
#define AES_CTRL_GCM_SHADOWED_PHASE_SAVE           (0x10u)
#define AES_CTRL_GCM_SHADOWED_PHASE_TAG            (0x20u)
#define AES_CTRL_GCM_SHADOWED_NUM_VALID_BYTES_MASK  (0x1Fu)
#define AES_CTRL_GCM_SHADOWED_NUM_VALID_BYTES_SHIFT (6u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_AES_REGS_H_ */
