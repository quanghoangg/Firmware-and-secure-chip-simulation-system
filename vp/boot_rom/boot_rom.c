#include "boot_ctrl.h"
#include "boot_flash.h"
#include "boot_uart.h"
#include "boot_util.h"
#include "cccd.h"
#include "uart_boot.h"

#ifdef CCCD_SECURE_BOOT
#include "boot_hash.h"
#include "boot_rng.h"
#include "secure_boot.h"
#endif

enum {
  kFlashEmptyWord = 0xFFFFFFFFu,
};

static __attribute__((noreturn)) void boot_halt(void) {
  for (;;) {
    __asm__ volatile("wfi");
  }
}

__attribute__((noreturn)) void boot_fatal(void) {
  (void)boot_flash_lock_readonly();
#ifdef CCCD_SECURE_BOOT
  boot_hash_clear();
  boot_rng_clear();
#endif
  boot_ctrl_trigger_fatal();
  boot_halt();
}

int main(void) {
  boot_ctrl_set_stage(kBootStageReset);

  const boot_lifecycle_t lifecycle = boot_ctrl_read_lifecycle();
  if (lifecycle == kBootLifecycleInvalid) {
    boot_uart1_set_enabled(false);
    boot_fatal();
  }

  const bool is_prod = (lifecycle == kBootLifecycleProd);
  boot_uart1_set_enabled(!is_prod);

  if (!boot_flash_init()) {
    boot_fatal();
  }

  const bool flash_empty = boot_flash_read_word(CCCD_ENTRY_OFFSET) == kFlashEmptyWord;
  if (is_prod) {
    if (flash_empty) {
      boot_fatal();
    }
  } else {
    const bool boot_mode = boot_ctrl_is_boot_mode();
    if (boot_mode || flash_empty) {
      boot_ctrl_set_stage(kBootStageUartBoot);
      if (!boot_mode) {
        boot_uart1_log("[BOOT] Flash empty, waiting on UART0...\r\n");
      }
      (void)uart_boot_load();
      boot_halt();
    }
  }

#ifdef CCCD_SECURE_BOOT
  const hardened_bool_t verified = secure_boot_verify();
  if (!hardened_is_true(verified)) {
    boot_fatal();
  }
  boot_random_jitter((uint32_t)boot_read_mcycle64());
  if (!hardened_is_true(verified)) {
    boot_fatal();
  }
#else
  boot_uart1_log("[BOOT] Booting flash...\r\n");
#endif

  boot_ctrl_set_stage(kBootStageHandoff);
  const hardened_bool_t locked = boot_ctrl_enable_flash_exec_and_lock();
  if (!hardened_is_true(locked)) {
    boot_fatal();
  }

  boot_flash_enable_exec();
  ((void (*)(void))(uintptr_t)CCCD_FLASH_ENTRY)();
  boot_fatal();
}
