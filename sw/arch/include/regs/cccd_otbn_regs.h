#ifndef CCCD_OTBN_REGS_H_
#define CCCD_OTBN_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware memory geometry */
#define OTBN_IMEM_SIZE_WORDS (4096u)
#define OTBN_IMEM_SIZE_BYTES (16384u)
#define OTBN_DMEM_SIZE_WORDS (4096u)
#define OTBN_DMEM_SIZE_BYTES (16384u)

typedef struct {
  __IO uint32_t INTR_STATE;        /* 0x0000: Interrupt state (RW1C) */
  __IO uint32_t INTR_ENABLE;       /* 0x0004: Interrupt enable */
  __O  uint32_t INTR_TEST;         /* 0x0008: Interrupt test */
  __O  uint32_t ALERT_TEST;        /* 0x000C: Alert test */
  __O  uint32_t CMD;               /* 0x0010: Command register */
  __IO uint32_t CTRL;              /* 0x0014: Control register */
  __I  uint32_t STATUS;            /* 0x0018: Status register */
  __I  uint32_t ERR_BITS;          /* 0x001C: Operation result error bits */
  __I  uint32_t FATAL_ALERT_CAUSE; /* 0x0020: Fatal alert cause */
  __I  uint32_t INSN_CNT;          /* 0x0024: Executed instruction count */
  __IO uint32_t LOAD_CHECKSUM;     /* 0x0028: Memory load CRC32 checksum */
  uint32_t      RESERVED0[2037];   /* 0x002C..0x1FFC: Reserved */
  __IO uint32_t SCRATCH[4];        /* 0x2000..0x200C: 128-bit software scratch */
  uint32_t      RESERVED1[2044];   /* 0x2010..0x3FFC: Reserved */
  __IO uint32_t IMEM[4096];        /* 0x4000..0x7FFC: Instruction memory (16 KB) */
  __IO uint32_t DMEM[4096];        /* 0x8000..0xBFFC: Data memory (16 KB) */
} OTBN_TypeDef;

_Static_assert(__builtin_offsetof(OTBN_TypeDef, INTR_STATE)        == 0x0000u, "OTBN INTR_STATE offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, INTR_ENABLE)       == 0x0004u, "OTBN INTR_ENABLE offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, INTR_TEST)         == 0x0008u, "OTBN INTR_TEST offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, ALERT_TEST)        == 0x000Cu, "OTBN ALERT_TEST offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, CMD)               == 0x0010u, "OTBN CMD offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, CTRL)              == 0x0014u, "OTBN CTRL offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, STATUS)            == 0x0018u, "OTBN STATUS offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, ERR_BITS)          == 0x001Cu, "OTBN ERR_BITS offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, FATAL_ALERT_CAUSE) == 0x0020u, "OTBN FATAL_ALERT_CAUSE offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, INSN_CNT)          == 0x0024u, "OTBN INSN_CNT offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, LOAD_CHECKSUM)     == 0x0028u, "OTBN LOAD_CHECKSUM offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, SCRATCH)           == 0x2000u, "OTBN SCRATCH offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, IMEM)              == 0x4000u, "OTBN IMEM offset");
_Static_assert(__builtin_offsetof(OTBN_TypeDef, DMEM)              == 0x8000u, "OTBN DMEM offset");

/* INTR_STATE / INTR_ENABLE / INTR_TEST bit positions */
#define OTBN_INTR_DONE_BIT (0u)

/* CMD register values */
#define OTBN_CMD_MASK          (0xFFu)
#define OTBN_CMD_SHIFT         (0u)
#define OTBN_CMD_EXECUTE       (0xD8u)
#define OTBN_CMD_SEC_WIPE_DMEM (0xC3u)
#define OTBN_CMD_SEC_WIPE_IMEM (0x1Eu)

/* CTRL register */
#define OTBN_CTRL_SOFTWARE_ERRS_FATAL_BIT (0u)
#define OTBN_CTRL_WFI_ENABLED_BIT         (1u)
#define OTBN_CTRL_URND_CTRL_ENABLED_BIT   (2u)

/* STATUS register values */
#define OTBN_STATUS_MASK                  (0xFFu)
#define OTBN_STATUS_SHIFT                 (0u)
#define OTBN_STATUS_IDLE                  (0x00u)
#define OTBN_STATUS_BUSY_EXECUTE          (0x01u)
#define OTBN_STATUS_BUSY_SEC_WIPE_DMEM    (0x02u)
#define OTBN_STATUS_BUSY_SEC_WIPE_IMEM    (0x03u)
#define OTBN_STATUS_BUSY_SEC_WIPE_INT     (0x04u)
#define OTBN_STATUS_LOCKED                (0xFFu)

/* ERR_BITS register */
#define OTBN_ERR_BITS_BAD_DATA_ADDR_BIT        (0u)
#define OTBN_ERR_BITS_BAD_INSN_ADDR_BIT        (1u)
#define OTBN_ERR_BITS_CALL_STACK_BIT           (2u)
#define OTBN_ERR_BITS_ILLEGAL_INSN_BIT         (3u)
#define OTBN_ERR_BITS_LOOP_BIT                 (4u)
#define OTBN_ERR_BITS_KEY_INVALID_BIT          (5u)
#define OTBN_ERR_BITS_RND_REP_CHK_FAIL_BIT     (6u)
#define OTBN_ERR_BITS_RND_FIPS_CHK_FAIL_BIT    (7u)
#define OTBN_ERR_BITS_MAI_SOFTWARE_ERROR_BIT   (8u)
#define OTBN_ERR_BITS_IMEM_INTG_VIOLATION_BIT  (16u)
#define OTBN_ERR_BITS_DMEM_INTG_VIOLATION_BIT  (17u)
#define OTBN_ERR_BITS_REG_INTG_VIOLATION_BIT   (18u)
#define OTBN_ERR_BITS_BUS_INTG_VIOLATION_BIT   (19u)
#define OTBN_ERR_BITS_BAD_INTERNAL_STATE_BIT   (20u)
#define OTBN_ERR_BITS_ILLEGAL_BUS_ACCESS_BIT   (21u)
#define OTBN_ERR_BITS_LIFECYCLE_ESCALATION_BIT (22u)
#define OTBN_ERR_BITS_FATAL_SOFTWARE_BIT       (23u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_OTBN_REGS_H_ */
