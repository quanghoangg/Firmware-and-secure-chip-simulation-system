#include "boot_ctrl.h"

#include "cccd.h"

boot_lifecycle_t boot_ctrl_read_lifecycle(void) {
  const uint32_t first = BOOT_CTRL->LIFECYCLE;
  __asm__ volatile("nop\nnop" ::: "memory");
  const uint32_t second = BOOT_CTRL->LIFECYCLE;

  if (first != second) {
    return kBootLifecycleInvalid;
  }
  if (first == BOOT_CTRL_LIFECYCLE_DEV) {
    return kBootLifecycleDev;
  }
  if (first == BOOT_CTRL_LIFECYCLE_PROD) {
    return kBootLifecycleProd;
  }
  return kBootLifecycleInvalid;
}

bool boot_ctrl_is_boot_mode(void) {
  return (BOOT_CTRL->STATUS & BOOT_CTRL_STATUS_BOOT_MODE_MASK) != 0u;
}

void boot_ctrl_set_stage(uint32_t stage) {
  BOOT_CTRL->BOOT_STAGE = stage;
}

hardened_bool_t boot_ctrl_enable_flash_exec_and_lock(void) {
  BOOT_CTRL->FLASH_EXEC_EN = BOOT_CTRL_FLASH_EXEC_EN_MAGIC;
  if (BOOT_CTRL->FLASH_EXEC_EN != BOOT_CTRL_FLASH_EXEC_EN_MAGIC) {
    return kHardenedBoolFalse;
  }

  BOOT_CTRL->LOCK = BOOT_CTRL_LOCK_MAGIC;

  const uint32_t status = BOOT_CTRL->STATUS;
  const bool locked = (status & BOOT_CTRL_STATUS_BOOT_LOCKED_MASK) != 0u;
  const bool fatal = (status & BOOT_CTRL_STATUS_FATAL_FAULT_MASK) != 0u;
  const bool exec_ok = BOOT_CTRL->FLASH_EXEC_EN == BOOT_CTRL_FLASH_EXEC_EN_MAGIC;

  if (locked && !fatal && exec_ok) {
    return kHardenedBoolTrue;
  }
  return kHardenedBoolFalse;
}

void boot_ctrl_trigger_fatal(void) {
  BOOT_CTRL->BOOT_STAGE = kBootStageFatal;
  BOOT_CTRL->FLASH_EXEC_EN = 0u;
  BOOT_CTRL->FATAL_FAULT = BOOT_CTRL_FATAL_FAULT_MAGIC;
}
