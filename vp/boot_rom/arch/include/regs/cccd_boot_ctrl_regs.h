#ifndef CCCD_BOOT_CTRL_REGS_H_
#define CCCD_BOOT_CTRL_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  __I uint32_t STATUS; /* 0x00: Boot mode pin status */
} BOOT_CTRL_TypeDef;

_Static_assert(__builtin_offsetof(BOOT_CTRL_TypeDef, STATUS) == 0x0u,
               "BOOT_CTRL STATUS offset");

/* STATUS register */
#define BOOT_CTRL_STATUS_BOOT_MODE_BIT  (0u)
#define BOOT_CTRL_STATUS_BOOT_MODE_MASK (0x1u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_BOOT_CTRL_REGS_H_ */
