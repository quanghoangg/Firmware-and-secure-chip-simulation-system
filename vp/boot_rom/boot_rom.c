#include "boot_flash.h"
#include "boot_uart.h"
#include "cccd.h"
#include "uart_boot.h"

#ifdef CCCD_SECURE_BOOT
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

int main(void) {
  if (!boot_flash_init()) {
    boot_halt();
  }

  const bool boot_mode = (BOOT_CTRL->STATUS & BOOT_CTRL_STATUS_BOOT_MODE_MASK) != 0u;
  const bool flash_empty = boot_flash_read_word(CCCD_ENTRY_OFFSET) == kFlashEmptyWord;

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

  boot_flash_enable_exec();
  ((void (*)(void))(uintptr_t)CCCD_FLASH_ENTRY)();
  boot_halt();
}
