#ifndef CCCD_BOOT_CTRL_H_
#define CCCD_BOOT_CTRL_H_

#include <stdbool.h>
#include <stdint.h>

#include "boot_util.h"

typedef uint32_t boot_lifecycle_t;

#define kBootLifecycleInvalid ((boot_lifecycle_t)0x00000000u)
#define kBootLifecycleDev     ((boot_lifecycle_t)0x5A5A5A5Au)
#define kBootLifecycleProd    ((boot_lifecycle_t)0xA5A5A5A5u)

enum {
  kBootStageReset     = 0x01u,
  kBootStageUartBoot  = 0x02u,
  kBootStageVerify    = 0x03u,
  kBootStageFastBoot  = 0x04u,
  kBootStageColdBoot  = 0x05u,
  kBootStageLocked    = 0x06u,
  kBootStageHandoff   = 0x07u,
  kBootStageFatal     = 0xFFu,
};

/* Redundantly reads BOOT_CTRL.LIFECYCLE; returns kBootLifecycleInvalid on mismatch. */
boot_lifecycle_t boot_ctrl_read_lifecycle(void);

/* Returns true if the boot_mode_i strap is asserted (always false in PROD). */
bool boot_ctrl_is_boot_mode(void);

/* Records boot progress in BOOT_CTRL.BOOT_STAGE (masked by HW outside DEV). */
void boot_ctrl_set_stage(uint32_t stage);

/* Enables BOOT_CTRL.FLASH_EXEC_EN, sets one-way LOCK, and verifies readback. */
hardened_bool_t boot_ctrl_enable_flash_exec_and_lock(void);

/* Disables flash execution and asserts BOOT_CTRL.FATAL_FAULT until reset. */
void boot_ctrl_trigger_fatal(void);

#endif /* CCCD_BOOT_CTRL_H_ */
