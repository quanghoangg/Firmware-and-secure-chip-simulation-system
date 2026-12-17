#ifndef CCCD_EDN_REGS_H_
#define CCCD_EDN_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __IO uint32_t INTR_STATE;                 /* 0x00: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;                /* 0x04: Interrupt enable */
  __O  uint32_t INTR_TEST;                  /* 0x08: Interrupt test */
  __O  uint32_t ALERT_TEST;                 /* 0x0C: Alert test */
  __IO uint32_t REGWEN;                     /* 0x10: Control register write enable */
  __IO uint32_t CTRL;                       /* 0x14: Control register */
  __IO uint32_t BOOT_INS_CMD;               /* 0x18: Boot instantiate command */
  __IO uint32_t BOOT_GEN_CMD;               /* 0x1C: Boot generate command */
  __O  uint32_t SW_CMD_REQ;                 /* 0x20: SW CSRNG command request */
  __I  uint32_t SW_CMD_STS;                 /* 0x24: SW command status */
  __I  uint32_t HW_CMD_STS;                 /* 0x28: HW command status */
  __O  uint32_t RESEED_CMD;                 /* 0x2C: Auto-mode reseed command */
  __O  uint32_t GENERATE_CMD;               /* 0x30: Auto-mode generate command */
  __IO uint32_t MAX_NUM_REQS_BETWEEN_RESEEDS; /* 0x34: Max requests between reseeds */
  __IO uint32_t RECOV_ALERT_STS;            /* 0x38: Recoverable alert status */
  __I  uint32_t ERR_CODE;                   /* 0x3C: Fatal error code */
  __IO uint32_t ERR_CODE_TEST;              /* 0x40: Error code test */
  __I  uint32_t MAIN_SM_STATE;              /* 0x44: Main FSM state */
} EDN_TypeDef;

_Static_assert(__builtin_offsetof(EDN_TypeDef, INTR_STATE)                   == 0x00u, "EDN INTR_STATE offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, INTR_ENABLE)                  == 0x04u, "EDN INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, INTR_TEST)                    == 0x08u, "EDN INTR_TEST offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, ALERT_TEST)                   == 0x0Cu, "EDN ALERT_TEST offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, REGWEN)                       == 0x10u, "EDN REGWEN offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, CTRL)                         == 0x14u, "EDN CTRL offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, BOOT_INS_CMD)                 == 0x18u, "EDN BOOT_INS_CMD offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, BOOT_GEN_CMD)                 == 0x1Cu, "EDN BOOT_GEN_CMD offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, SW_CMD_REQ)                   == 0x20u, "EDN SW_CMD_REQ offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, SW_CMD_STS)                   == 0x24u, "EDN SW_CMD_STS offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, HW_CMD_STS)                   == 0x28u, "EDN HW_CMD_STS offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, RESEED_CMD)                   == 0x2Cu, "EDN RESEED_CMD offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, GENERATE_CMD)                 == 0x30u, "EDN GENERATE_CMD offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, MAX_NUM_REQS_BETWEEN_RESEEDS) == 0x34u, "EDN MAX_NUM_REQS_BETWEEN_RESEEDS offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, RECOV_ALERT_STS)              == 0x38u, "EDN RECOV_ALERT_STS offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, ERR_CODE)                     == 0x3Cu, "EDN ERR_CODE offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, ERR_CODE_TEST)                == 0x40u, "EDN ERR_CODE_TEST offset");
_Static_assert(__builtin_offsetof(EDN_TypeDef, MAIN_SM_STATE)                == 0x44u, "EDN MAIN_SM_STATE offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define EDN_INTR_EDN_CMD_REQ_DONE_BIT (0u)
#define EDN_INTR_EDN_FATAL_ERR_BIT    (1u)

/* REGWEN register */
#define EDN_REGWEN_BIT (0u)

/* CTRL register */
#define EDN_CTRL_RESVAL              (0x9999u)
#define EDN_CTRL_EDN_ENABLE_MASK     (0xFu)
#define EDN_CTRL_EDN_ENABLE_SHIFT    (0u)
#define EDN_CTRL_BOOT_REQ_MODE_MASK  (0xFu)
#define EDN_CTRL_BOOT_REQ_MODE_SHIFT (4u)
#define EDN_CTRL_AUTO_REQ_MODE_MASK  (0xFu)
#define EDN_CTRL_AUTO_REQ_MODE_SHIFT (8u)
#define EDN_CTRL_CMD_FIFO_RST_MASK   (0xFu)
#define EDN_CTRL_CMD_FIFO_RST_SHIFT  (12u)

/* SW_CMD_STS register */
#define EDN_SW_CMD_STS_CMD_REG_RDY_BIT (0u)
#define EDN_SW_CMD_STS_CMD_RDY_BIT     (1u)
#define EDN_SW_CMD_STS_CMD_ACK_BIT     (2u)
#define EDN_SW_CMD_STS_CMD_STS_MASK    (0x7u)
#define EDN_SW_CMD_STS_CMD_STS_SHIFT   (3u)

/* HW_CMD_STS register */
#define EDN_HW_CMD_STS_BOOT_MODE_BIT (0u)
#define EDN_HW_CMD_STS_AUTO_MODE_BIT (1u)
#define EDN_HW_CMD_STS_CMD_TYPE_MASK  (0xFu)
#define EDN_HW_CMD_STS_CMD_TYPE_SHIFT (2u)
#define EDN_HW_CMD_STS_CMD_ACK_BIT   (6u)
#define EDN_HW_CMD_STS_CMD_STS_MASK  (0x7u)
#define EDN_HW_CMD_STS_CMD_STS_SHIFT (7u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_EDN_REGS_H_ */
