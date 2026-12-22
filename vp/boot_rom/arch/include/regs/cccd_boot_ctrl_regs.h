#ifndef CCCD_BOOT_CTRL_REGS_H_
#define CCCD_BOOT_CTRL_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __I  uint32_t STATUS;        /* 0x00: Boot mode, lock, and fatal status */
  __I  uint32_t LIFECYCLE;     /* 0x04: Multi-bit lifecycle state */
  __O  uint32_t LOCK;          /* 0x08: One-way boot lock until reset */
  __IO uint32_t FLASH_EXEC_EN; /* 0x0C: Multi-bit flash execution enable */
  __O  uint32_t FATAL_FAULT;   /* 0x10: Fatal alert and zeroization trigger */
  __IO uint32_t BOOT_STAGE;    /* 0x14: Boot progress telemetry (DEV only) */
} BOOT_CTRL_TypeDef;

_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, STATUS)        == 0x00u, "BOOT_CTRL STATUS offset");
_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, LIFECYCLE)     == 0x04u, "BOOT_CTRL LIFECYCLE offset");
_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, LOCK)          == 0x08u, "BOOT_CTRL LOCK offset");
_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, FLASH_EXEC_EN) == 0x0Cu, "BOOT_CTRL FLASH_EXEC_EN offset");
_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, FATAL_FAULT)   == 0x10u, "BOOT_CTRL FATAL_FAULT offset");
_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, BOOT_STAGE)    == 0x14u, "BOOT_CTRL BOOT_STAGE offset");

/* STATUS register bits */
#define BOOT_CTRL_STATUS_BOOT_MODE_BIT    (0u)
#define BOOT_CTRL_STATUS_BOOT_MODE_MASK   (0x1u << 0)
#define BOOT_CTRL_STATUS_BOOT_LOCKED_BIT  (1u)
#define BOOT_CTRL_STATUS_BOOT_LOCKED_MASK (0x1u << 1)
#define BOOT_CTRL_STATUS_FATAL_FAULT_BIT  (2u)
#define BOOT_CTRL_STATUS_FATAL_FAULT_MASK (0x1u << 2)

/* Multi-bit register encodings (docs/BOOT_FLOW_SPEC.md Section 7.1) */
#define BOOT_CTRL_LIFECYCLE_DEV           (0x5A5A5A5Au)
#define BOOT_CTRL_LIFECYCLE_PROD          (0xA5A5A5A5u)
#define BOOT_CTRL_LOCK_MAGIC              (0x69696969u)
#define BOOT_CTRL_FLASH_EXEC_EN_MAGIC     (0x96969696u)
#define BOOT_CTRL_FATAL_FAULT_MAGIC       (0xDEADFA17u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_BOOT_CTRL_REGS_H_ */
