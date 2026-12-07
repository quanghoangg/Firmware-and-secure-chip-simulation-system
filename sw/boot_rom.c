#include "cccd.h"
#include "cccd_hal_flash.h"
#include "hw/top/flash_ctrl_regs.h"
#include "sw/device/lib/base/bitfield.h"
#include "sw/device/lib/base/mmio.h"
#include "sw/device/lib/base/multibits.h"

int main(void) {
  const FLASH_HandleTypeDef controller = {.Instance = CCCD_FLASH_CTRL_BASE};
  if (HAL_FLASH_Init(&controller) != HAL_OK) {
    return 1;
  }

  const mmio_region_t flash = mmio_region_from_addr(controller.Instance);
  const uint32_t region = bitfield_field32_write(FLASH_CTRL_DEFAULT_REGION_REG_RESVAL,
                                                 FLASH_CTRL_DEFAULT_REGION_RD_EN_FIELD,
                                                 kMultiBitBool4True);
  mmio_region_write32(flash, FLASH_CTRL_DEFAULT_REGION_REG_OFFSET, region);
  mmio_region_write32(flash, FLASH_CTRL_EXEC_REG_OFFSET, FLASH_CTRL_PARAM_EXEC_EN);
  ((void (*)(void))CCCD_FLASH_ENTRY)();
  return 1;
}
