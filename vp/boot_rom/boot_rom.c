#include "cccd.h"
#include "uart_boot.h"

#ifdef CCCD_SECURE_BOOT
#include "secure_boot.h"
#endif

int main(void) {
  if ((FLASH_CTRL->STATUS & FLASH_CTRL_STATUS_INITIALIZED) == 0u) {
    FLASH_CTRL->INIT = FLASH_CTRL_INIT_VAL;
    unsigned polls_remaining = 200000u;
    while ((FLASH_CTRL->STATUS & FLASH_CTRL_STATUS_INITIALIZED) == 0u) {
      if (--polls_remaining == 0u) {
        return 1;
      }
    }
  }

  FLASH_CTRL->DEFAULT_REGION = CCCD_FIELD_SET(
      FLASH_CTRL_DEFAULT_REGION_RESVAL,
      FLASH_CTRL_DEFAULT_REGION_RD_EN_MASK,
      FLASH_CTRL_DEFAULT_REGION_RD_EN_POS,
      CCCD_MUBI4_TRUE);

  if (!uart_boot_load()) {
    return 1;
  }

#ifdef CCCD_SECURE_BOOT
  if (!secure_boot_verify()) {
    return 1;
  }
#endif

  FLASH_CTRL->EXEC = FLASH_CTRL_PARAM_EXEC_EN;
  __asm__ volatile("fence.i" ::: "memory");
  ((void (*)(void))(uintptr_t)CCCD_FLASH_ENTRY)();
  return 1;
}
