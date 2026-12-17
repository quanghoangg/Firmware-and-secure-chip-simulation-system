#include "cccd.h"
#include "uart_boot.h"

#ifdef CCCD_SECURE_BOOT
#include "secure_boot.h"
#endif

static __attribute__((noreturn)) void boot_halt(void) {
  for (;;) {
    __asm__ volatile("wfi");
  }
}

int main(void) {
  if ((FLASH_CTRL->STATUS & FLASH_CTRL_STATUS_INITIALIZED) == 0u) {
    FLASH_CTRL->INIT = FLASH_CTRL_INIT_VAL;
    unsigned polls_remaining = 200000u;
    while ((FLASH_CTRL->STATUS & FLASH_CTRL_STATUS_INITIALIZED) == 0u) {
      if (--polls_remaining == 0u) {
        boot_halt();
      }
    }
  }

  FLASH_CTRL->DEFAULT_REGION = CCCD_FIELD_SET(
      FLASH_CTRL_DEFAULT_REGION_RESVAL,
      FLASH_CTRL_DEFAULT_REGION_RD_EN_MASK,
      FLASH_CTRL_DEFAULT_REGION_RD_EN_POS,
      CCCD_MUBI4_TRUE);

  const bool boot_mode = (BOOT_CTRL->STATUS & BOOT_CTRL_STATUS_BOOT_MODE_MASK) != 0u;
  const bool flash_empty =
      (*(volatile const uint32_t *)(uintptr_t)CCCD_FLASH_ENTRY) == 0xFFFFFFFFu;

  if (boot_mode || flash_empty) {
    if (!boot_mode) {
      boot_uart1_log("[BOOT] Flash empty, waiting on UART0...\r\n");
    }
    (void)uart_boot_load();
    boot_halt();
  }

#ifdef CCCD_SECURE_BOOT
  if (!secure_boot_verify()) {
    boot_halt();
  }
#else
  boot_uart1_log("[BOOT] Booting flash...\r\n");
#endif

  FLASH_CTRL->EXEC = FLASH_CTRL_PARAM_EXEC_EN;
  __asm__ volatile("fence.i" ::: "memory");
  ((void (*)(void))(uintptr_t)CCCD_FLASH_ENTRY)();
  boot_halt();
}
