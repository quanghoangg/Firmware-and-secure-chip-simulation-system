#ifndef CCCD_CSRNG_REGS_H_
#define CCCD_CSRNG_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define CSRNG_PARAM_NUM_APPS (3u)

typedef struct {
  __IO uint32_t INTR_STATE;                    /* 0x00: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;                   /* 0x04: Interrupt enable */
  __O  uint32_t INTR_TEST;                     /* 0x08: Interrupt test */
  __O  uint32_t ALERT_TEST;                    /* 0x0C: Alert test */
  __IO uint32_t REGWEN;                        /* 0x10: Control register write enable */
  __IO uint32_t CTRL;                          /* 0x14: Control register */
  __O  uint32_t CMD_REQ;                       /* 0x18: Command request register */
  __IO uint32_t RESEED_INTERVAL;               /* 0x1C: Max generate reqs between reseeds */
  __I  uint32_t RESEED_COUNTER[3];             /* 0x20..0x28: Per-app reseed counters */
  __I  uint32_t SW_CMD_STS;                    /* 0x2C: SW application command status */
  __I  uint32_t GENBITS_VLD;                   /* 0x30: Generated bits valid status */
  __I  uint32_t GENBITS;                       /* 0x34: Generated bits FIFO read */
  __IO uint32_t INT_STATE_READ_ENABLE_REGWEN;  /* 0x38: Internal state read enable lock */
  __IO uint32_t INT_STATE_READ_ENABLE;         /* 0x3C: Internal state read enable */
  __IO uint32_t INT_STATE_NUM_REGWEN;          /* 0x40: Internal state instance lock */
  __IO uint32_t INT_STATE_NUM;                 /* 0x44: Internal state instance selector */
  __IO uint32_t INT_STATE_VAL;                 /* 0x48: Internal state read/write value */
  __IO uint32_t FIPS_FORCE;                    /* 0x4C: FIPS compliance force */
  __IO uint32_t GEN_ABORT_REGWEN;              /* 0x50: Generate abort write enable */
  __IO uint32_t GEN_ABORT[3];                  /* 0x54..0x5C: Generate abort requests */
  __IO uint32_t GEN_ABORT_STATUS[3];           /* 0x60..0x68: Generate abort status */
  __IO uint32_t HW_EXC_STS;                    /* 0x6C: HW instance exception status */
  __IO uint32_t RECOV_ALERT_STS;               /* 0x70: Recoverable alert status */
  __I  uint32_t ERR_CODE;                      /* 0x74: Fatal error code */
  __IO uint32_t ERR_CODE_TEST;                 /* 0x78: Error code test */
  __I  uint32_t MAIN_SM_STATE;                 /* 0x7C: Main FSM state */
  __IO uint32_t INT_STATE_WRITE_ENABLE_REGWEN; /* 0x80: Internal state write enable lock */
  __IO uint32_t INT_STATE_WRITE_ENABLE;        /* 0x84: Internal state write enable */
  __IO uint32_t INT_STATE_HALT_ENABLE_REGWEN;  /* 0x88: Internal state halt enable lock */
  __IO uint32_t INT_STATE_HALT_ENABLE;         /* 0x8C: Internal state halt enable */
  __IO uint32_t INT_STATE_HALT;                /* 0x90: Internal state halt request */
  __I  uint32_t INT_STATE_STS;                 /* 0x94: Internal state halt status */
} CSRNG_TypeDef;

_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INTR_STATE)                    == 0x00u, "CSRNG INTR_STATE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INTR_ENABLE)                   == 0x04u, "CSRNG INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INTR_TEST)                     == 0x08u, "CSRNG INTR_TEST offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, ALERT_TEST)                    == 0x0Cu, "CSRNG ALERT_TEST offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, REGWEN)                        == 0x10u, "CSRNG REGWEN offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, CTRL)                          == 0x14u, "CSRNG CTRL offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, CMD_REQ)                       == 0x18u, "CSRNG CMD_REQ offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, RESEED_INTERVAL)               == 0x1Cu, "CSRNG RESEED_INTERVAL offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, RESEED_COUNTER)                == 0x20u, "CSRNG RESEED_COUNTER offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, SW_CMD_STS)                    == 0x2Cu, "CSRNG SW_CMD_STS offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, GENBITS_VLD)                   == 0x30u, "CSRNG GENBITS_VLD offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, GENBITS)                       == 0x34u, "CSRNG GENBITS offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_READ_ENABLE_REGWEN)  == 0x38u, "CSRNG INT_STATE_READ_ENABLE_REGWEN offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_READ_ENABLE)         == 0x3Cu, "CSRNG INT_STATE_READ_ENABLE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_NUM_REGWEN)          == 0x40u, "CSRNG INT_STATE_NUM_REGWEN offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_NUM)                 == 0x44u, "CSRNG INT_STATE_NUM offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_VAL)                 == 0x48u, "CSRNG INT_STATE_VAL offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, FIPS_FORCE)                    == 0x4Cu, "CSRNG FIPS_FORCE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, GEN_ABORT_REGWEN)              == 0x50u, "CSRNG GEN_ABORT_REGWEN offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, GEN_ABORT)                     == 0x54u, "CSRNG GEN_ABORT offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, GEN_ABORT_STATUS)              == 0x60u, "CSRNG GEN_ABORT_STATUS offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, HW_EXC_STS)                    == 0x6Cu, "CSRNG HW_EXC_STS offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, RECOV_ALERT_STS)               == 0x70u, "CSRNG RECOV_ALERT_STS offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, ERR_CODE)                      == 0x74u, "CSRNG ERR_CODE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, ERR_CODE_TEST)                 == 0x78u, "CSRNG ERR_CODE_TEST offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, MAIN_SM_STATE)                 == 0x7Cu, "CSRNG MAIN_SM_STATE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_WRITE_ENABLE_REGWEN) == 0x80u, "CSRNG INT_STATE_WRITE_ENABLE_REGWEN offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_WRITE_ENABLE)        == 0x84u, "CSRNG INT_STATE_WRITE_ENABLE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_HALT_ENABLE_REGWEN)  == 0x88u, "CSRNG INT_STATE_HALT_ENABLE_REGWEN offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_HALT_ENABLE)         == 0x8Cu, "CSRNG INT_STATE_HALT_ENABLE offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_HALT)                == 0x90u, "CSRNG INT_STATE_HALT offset");
_Static_assert(__builtin_offsetof(CSRNG_TypeDef, INT_STATE_STS)                 == 0x94u, "CSRNG INT_STATE_STS offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define CSRNG_INTR_CS_CMD_REQ_DONE_BIT (0u)
#define CSRNG_INTR_CS_ENTROPY_REQ_BIT  (1u)
#define CSRNG_INTR_CS_HW_INST_EXC_BIT  (2u)
#define CSRNG_INTR_CS_FATAL_ERR_BIT    (3u)

/* REGWEN register */
#define CSRNG_REGWEN_BIT (0u)

/* CTRL register */
#define CSRNG_CTRL_RESVAL                  (0x99999u)
#define CSRNG_CTRL_ENABLE_MASK             (0xFu)
#define CSRNG_CTRL_ENABLE_SHIFT            (0u)
#define CSRNG_CTRL_SW_APP_ENABLE_MASK      (0xFu)
#define CSRNG_CTRL_SW_APP_ENABLE_SHIFT     (4u)
#define CSRNG_CTRL_READ_INT_STATE_MASK     (0xFu)
#define CSRNG_CTRL_READ_INT_STATE_SHIFT    (8u)
#define CSRNG_CTRL_WRITE_INT_STATE_MASK    (0xFu)
#define CSRNG_CTRL_WRITE_INT_STATE_SHIFT   (12u)
#define CSRNG_CTRL_FIPS_FORCE_ENABLE_MASK  (0xFu)
#define CSRNG_CTRL_FIPS_FORCE_ENABLE_SHIFT (16u)

/* SW_CMD_STS register */
#define CSRNG_SW_CMD_STS_CMD_RDY_BIT                 (1u)
#define CSRNG_SW_CMD_STS_CMD_ACK_BIT                 (2u)
#define CSRNG_SW_CMD_STS_CMD_STS_MASK                (0x7u)
#define CSRNG_SW_CMD_STS_CMD_STS_SHIFT               (3u)
#define CSRNG_SW_CMD_STS_CMD_STS_SUCCESS             (0x0u)
#define CSRNG_SW_CMD_STS_CMD_STS_INVALID_ACMD        (0x1u)
#define CSRNG_SW_CMD_STS_CMD_STS_INVALID_GEN_CMD     (0x2u)
#define CSRNG_SW_CMD_STS_CMD_STS_INVALID_CMD_SEQ     (0x3u)
#define CSRNG_SW_CMD_STS_CMD_STS_RESEED_CNT_EXCEEDED (0x4u)
#define CSRNG_SW_CMD_STS_CMD_STS_GEN_ABORTED         (0x5u)

/* GENBITS_VLD register */
#define CSRNG_GENBITS_VLD_GENBITS_VLD_BIT  (0u)
#define CSRNG_GENBITS_VLD_GENBITS_FIPS_BIT (1u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_CSRNG_REGS_H_ */
