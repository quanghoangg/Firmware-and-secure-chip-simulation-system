#ifndef CCCD_CSRNG_REGS_H_
#define CCCD_CSRNG_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __IO uint32_t INTR_STATE;                    /* 0x00: Interrupt State */
  __IO uint32_t INTR_ENABLE;                   /* 0x04: Interrupt Enable */
  __O  uint32_t INTR_TEST;                     /* 0x08: Interrupt Test */
  __O  uint32_t ALERT_TEST;                    /* 0x0C: Alert Test */
  __IO uint32_t REGWEN;                        /* 0x10: Control Register Write Enable */
  __IO uint32_t CTRL;                          /* 0x14: Control */
  __O  uint32_t CMD_REQ;                       /* 0x18: Command Request */
  __IO uint32_t RESEED_INTERVAL;               /* 0x1C: Max Generates Between Reseeds */
  __I  uint32_t RESEED_COUNTER[3];             /* 0x20..0x28: Reseed Counters */
  __I  uint32_t SW_CMD_STS;                    /* 0x2C: SW Application Command Status */
  __I  uint32_t GENBITS_VLD;                   /* 0x30: Generate Bits Valid */
  __I  uint32_t GENBITS;                       /* 0x34: Generate Bits Data */
  __IO uint32_t INT_STATE_READ_ENABLE_REGWEN;  /* 0x38: Internal State Read Enable REGWEN */
  __IO uint32_t INT_STATE_READ_ENABLE;         /* 0x3C: Internal State Read Enable */
  __IO uint32_t INT_STATE_NUM_REGWEN;          /* 0x40: Internal State Index REGWEN */
  __IO uint32_t INT_STATE_NUM;                 /* 0x44: Internal State Instance Index */
  __IO uint32_t INT_STATE_VAL;                 /* 0x48: Internal State Read/Write Value */
  __IO uint32_t FIPS_FORCE;                    /* 0x4C: FIPS Force */
  __IO uint32_t GEN_ABORT_REGWEN;              /* 0x50: Generate Abort REGWEN */
  __IO uint32_t GEN_ABORT[3];                  /* 0x54..0x5C: Generate Abort Request */
  __I  uint32_t GEN_ABORT_STATUS[3];           /* 0x60..0x68: Generate Abort Status */
  __IO uint32_t HW_EXC_STS;                    /* 0x6C: Hardware Exception Status */
  __IO uint32_t RECOV_ALERT_STS;               /* 0x70: Recoverable Alert Status */
  __I  uint32_t ERR_CODE;                      /* 0x74: Error Code */
  __IO uint32_t ERR_CODE_TEST;                 /* 0x78: Error Code Test */
  __I  uint32_t MAIN_SM_STATE;                 /* 0x7C: Main State Machine State */
  __IO uint32_t INT_STATE_WRITE_ENABLE_REGWEN; /* 0x80: Internal State Write Enable REGWEN */
  __IO uint32_t INT_STATE_WRITE_ENABLE;        /* 0x84: Internal State Write Enable */
  __IO uint32_t INT_STATE_HALT_ENABLE_REGWEN;  /* 0x88: Internal State Halt Enable REGWEN */
  __IO uint32_t INT_STATE_HALT_ENABLE;         /* 0x8C: Internal State Halt Enable */
  __IO uint32_t INT_STATE_HALT;                /* 0x90: Internal State Halt */
  __I  uint32_t INT_STATE_STS;                 /* 0x94: Internal State Halt Status */
} CCCD_CSRNG_TypeDef;

_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INTR_STATE)                    == 0x00u, "CSRNG INTR_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INTR_ENABLE)                   == 0x04u, "CSRNG INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INTR_TEST)                     == 0x08u, "CSRNG INTR_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, ALERT_TEST)                    == 0x0Cu, "CSRNG ALERT_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, REGWEN)                        == 0x10u, "CSRNG REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, CTRL)                          == 0x14u, "CSRNG CTRL offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, CMD_REQ)                       == 0x18u, "CSRNG CMD_REQ offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, RESEED_INTERVAL)               == 0x1Cu, "CSRNG RESEED_INTERVAL offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, RESEED_COUNTER)                == 0x20u, "CSRNG RESEED_COUNTER offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, SW_CMD_STS)                    == 0x2Cu, "CSRNG SW_CMD_STS offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, GENBITS_VLD)                   == 0x30u, "CSRNG GENBITS_VLD offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, GENBITS)                       == 0x34u, "CSRNG GENBITS offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_READ_ENABLE_REGWEN)  == 0x38u, "CSRNG INT_STATE_READ_ENABLE_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_READ_ENABLE)         == 0x3Cu, "CSRNG INT_STATE_READ_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_NUM_REGWEN)          == 0x40u, "CSRNG INT_STATE_NUM_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_NUM)                 == 0x44u, "CSRNG INT_STATE_NUM offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_VAL)                 == 0x48u, "CSRNG INT_STATE_VAL offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, FIPS_FORCE)                    == 0x4Cu, "CSRNG FIPS_FORCE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, GEN_ABORT_REGWEN)              == 0x50u, "CSRNG GEN_ABORT_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, GEN_ABORT)                     == 0x54u, "CSRNG GEN_ABORT offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, GEN_ABORT_STATUS)              == 0x60u, "CSRNG GEN_ABORT_STATUS offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, HW_EXC_STS)                    == 0x6Cu, "CSRNG HW_EXC_STS offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, RECOV_ALERT_STS)               == 0x70u, "CSRNG RECOV_ALERT_STS offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, ERR_CODE)                      == 0x74u, "CSRNG ERR_CODE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, ERR_CODE_TEST)                 == 0x78u, "CSRNG ERR_CODE_TEST offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, MAIN_SM_STATE)                 == 0x7Cu, "CSRNG MAIN_SM_STATE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_WRITE_ENABLE_REGWEN) == 0x80u, "CSRNG INT_STATE_WRITE_ENABLE_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_WRITE_ENABLE)        == 0x84u, "CSRNG INT_STATE_WRITE_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_HALT_ENABLE_REGWEN)  == 0x88u, "CSRNG INT_STATE_HALT_ENABLE_REGWEN offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_HALT_ENABLE)         == 0x8Cu, "CSRNG INT_STATE_HALT_ENABLE offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_HALT)                == 0x90u, "CSRNG INT_STATE_HALT offset");
_Static_assert(__builtin_offsetof(CCCD_CSRNG_TypeDef, INT_STATE_STS)                 == 0x94u, "CSRNG INT_STATE_STS offset");

/* REGWEN register */
#define CSRNG_REGWEN_RESVAL                   (0x1u)
#define CSRNG_REGWEN_EN                       CCCD_BIT(0u)

/* CTRL register */
#define CSRNG_CTRL_RESVAL                     (0x99999u)
#define CSRNG_CTRL_ENABLE_POS                 (0u)
#define CSRNG_CTRL_ENABLE_MASK                (0xFu)
#define CSRNG_CTRL_SW_APP_ENABLE_POS          (4u)
#define CSRNG_CTRL_SW_APP_ENABLE_MASK         (0xFu)
#define CSRNG_CTRL_READ_INT_STATE_POS         (8u)
#define CSRNG_CTRL_READ_INT_STATE_MASK        (0xFu)
#define CSRNG_CTRL_WRITE_INT_STATE_POS        (12u)
#define CSRNG_CTRL_WRITE_INT_STATE_MASK       (0xFu)
#define CSRNG_CTRL_FIPS_FORCE_ENABLE_POS      (16u)
#define CSRNG_CTRL_FIPS_FORCE_ENABLE_MASK     (0xFu)

/* SW_CMD_STS register */
#define CSRNG_SW_CMD_STS_RESVAL               (0x0u)
#define CSRNG_SW_CMD_STS_CMD_RDY              CCCD_BIT(1u)
#define CSRNG_SW_CMD_STS_CMD_ACK              CCCD_BIT(2u)
#define CSRNG_SW_CMD_STS_CMD_STS_POS          (3u)
#define CSRNG_SW_CMD_STS_CMD_STS_MASK         (0x7u)
#define CSRNG_SW_CMD_STS_CMD_STS_SUCCESS      (0x0u)

/* GENBITS_VLD register */
#define CSRNG_GENBITS_VLD_RESVAL              (0x0u)
#define CSRNG_GENBITS_VLD_GENBITS_VLD         CCCD_BIT(0u)
#define CSRNG_GENBITS_VLD_GENBITS_FIPS        CCCD_BIT(1u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_CSRNG_REGS_H_ */
