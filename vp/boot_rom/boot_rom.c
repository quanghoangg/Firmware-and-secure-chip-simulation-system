#include "cccd.h"
#include "hw/top/flash_ctrl_regs.h"
#include "sw/device/lib/base/multibits.h"
#include "uart_boot.h"

#ifdef CCCD_SECURE_BOOT
#include "secure_boot.h"
#endif

#define FLASH_REG32(offset) (*(volatile uint32_t *)(CCCD_FLASH_CTRL_BASE + (offset)))

int main(void) {
  const uint32_t initialized = 1u << FLASH_CTRL_STATUS_INITIALIZED_BIT;
  if ((FLASH_REG32(FLASH_CTRL_STATUS_REG_OFFSET) & initialized) == 0) {
    FLASH_REG32(FLASH_CTRL_INIT_REG_OFFSET) = 1u << FLASH_CTRL_INIT_VAL_BIT;
    unsigned polls_remaining = 200000;
    while ((FLASH_REG32(FLASH_CTRL_STATUS_REG_OFFSET) & initialized) == 0) {
      if (--polls_remaining == 0) {
        return 1;
      }
    }
  }

  const uint32_t read_mask =
      FLASH_CTRL_DEFAULT_REGION_RD_EN_MASK << FLASH_CTRL_DEFAULT_REGION_RD_EN_OFFSET;
  FLASH_REG32(FLASH_CTRL_DEFAULT_REGION_REG_OFFSET) =
      (FLASH_CTRL_DEFAULT_REGION_REG_RESVAL & ~read_mask) |
      (kMultiBitBool4True << FLASH_CTRL_DEFAULT_REGION_RD_EN_OFFSET);

  if (!uart_boot_load()) {
    return 1;
  }

#ifdef CCCD_SECURE_BOOT
  if (!secure_boot_verify()) {
    return 1;
  }
#endif

  FLASH_REG32(FLASH_CTRL_EXEC_REG_OFFSET) = FLASH_CTRL_PARAM_EXEC_EN;
  __asm__ volatile("fence.i" ::: "memory");
  ((void (*)(void))CCCD_FLASH_ENTRY)();
  return 1;
}
