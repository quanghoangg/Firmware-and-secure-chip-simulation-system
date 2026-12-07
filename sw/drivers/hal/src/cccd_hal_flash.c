#include "cccd_hal_flash.h"

#include "cccd.h"
#include "cccd_hal_internal.h"
#include "hw/top/flash_ctrl_regs.h"
#include "sw/device/lib/base/bitfield.h"
#include "sw/device/lib/base/multibits.h"

_Static_assert(CCCD_FLASH_PAGE_SIZE == FLASH_CTRL_PARAM_BYTES_PER_PAGE,
               "Flash page geometry must match flash_ctrl");
_Static_assert(CCCD_FLASH_BANK_SIZE == FLASH_CTRL_PARAM_BYTES_PER_BANK &&
                   CCCD_FLASH_SIZE == CCCD_FLASH_BANK_SIZE * FLASH_CTRL_PARAM_REG_NUM_BANKS,
               "Flash bank geometry must match flash_ctrl");

static bool valid_range(uintptr_t address, size_t word_count) {
  return address >= CCCD_FLASH_BASE && address - CCCD_FLASH_BASE < CCCD_FLASH_SIZE &&
         address % sizeof(uint32_t) == 0 && word_count != 0 &&
         word_count <= (CCCD_FLASH_SIZE - (address - CCCD_FLASH_BASE)) / sizeof(uint32_t);
}

static HAL_StatusTypeDef wait_for_idle(mmio_region_t regs) {
  const uint32_t ready = 1u << FLASH_CTRL_CTRL_REGWEN_EN_BIT;
  return hal_wait_bits(regs, FLASH_CTRL_CTRL_REGWEN_REG_OFFSET, ready, ready, 0);
}

HAL_StatusTypeDef HAL_FLASH_Init(const FLASH_HandleTypeDef *flash) {
  if (flash == NULL || flash->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(flash->Instance);
  const uint32_t initialized = 1u << FLASH_CTRL_STATUS_INITIALIZED_BIT;
  if ((mmio_region_read32(regs, FLASH_CTRL_STATUS_REG_OFFSET) & initialized) == 0) {
    mmio_region_write32(regs, FLASH_CTRL_INIT_REG_OFFSET, 1u << FLASH_CTRL_INIT_VAL_BIT);
  }
  return hal_wait_bits(regs, FLASH_CTRL_STATUS_REG_OFFSET, initialized, initialized, 0);
}

HAL_StatusTypeDef HAL_FLASH_ConfigureDataRegion(const FLASH_HandleTypeDef *flash,
                                               unsigned region_index, uintptr_t address,
                                               size_t page_count, bool writable) {
  if (flash == NULL || flash->Instance == 0 || region_index >= FLASH_CTRL_PARAM_NUM_REGIONS ||
      address % CCCD_FLASH_PAGE_SIZE != 0 || page_count > CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE ||
      !valid_range(address, page_count * (CCCD_FLASH_PAGE_SIZE / sizeof(uint32_t)))) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(flash->Instance);
  HAL_StatusTypeDef status = wait_for_idle(regs);
  if (status != HAL_OK) {
    return status;
  }

  const ptrdiff_t index_offset = region_index * sizeof(uint32_t);
  const uint32_t regwen =
      mmio_region_read32(regs, FLASH_CTRL_REGION_CFG_REGWEN_0_REG_OFFSET + index_offset);
  if (!bitfield_bit32_read(regwen, FLASH_CTRL_REGION_CFG_REGWEN_0_REGION_0_BIT)) {
    return HAL_ERROR;
  }

  const uint32_t page = (address - CCCD_FLASH_BASE) / CCCD_FLASH_PAGE_SIZE;
  uint32_t bounds = bitfield_field32_write(0, FLASH_CTRL_MP_REGION_0_BASE_0_FIELD, page);
  bounds = bitfield_field32_write(bounds, FLASH_CTRL_MP_REGION_0_SIZE_0_FIELD, page_count);

  const uint32_t write_enable = writable ? kMultiBitBool4True : kMultiBitBool4False;
  uint32_t config = FLASH_CTRL_MP_REGION_CFG_0_REG_RESVAL;
  config = bitfield_field32_write(config, FLASH_CTRL_MP_REGION_CFG_0_EN_0_FIELD, kMultiBitBool4True);
  config = bitfield_field32_write(config, FLASH_CTRL_MP_REGION_CFG_0_RD_EN_0_FIELD, kMultiBitBool4True);
  config = bitfield_field32_write(config, FLASH_CTRL_MP_REGION_CFG_0_PROG_EN_0_FIELD, write_enable);
  config = bitfield_field32_write(config, FLASH_CTRL_MP_REGION_CFG_0_ERASE_EN_0_FIELD, write_enable);

  mmio_region_write32(regs, FLASH_CTRL_MP_REGION_0_REG_OFFSET + index_offset, bounds);
  mmio_region_write32(regs, FLASH_CTRL_MP_REGION_CFG_0_REG_OFFSET + index_offset, config);
  return HAL_OK;
}

static HAL_StatusTypeDef start_operation(mmio_region_t regs, uintptr_t address,
                                         uint32_t operation, size_t word_count) {
  HAL_StatusTypeDef status = wait_for_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  mmio_region_write32(regs, FLASH_CTRL_OP_STATUS_REG_OFFSET, 0);
  mmio_region_write32(regs, FLASH_CTRL_ADDR_REG_OFFSET, address - CCCD_FLASH_BASE);
  uint32_t control = bitfield_field32_write(FLASH_CTRL_CONTROL_REG_RESVAL,
                                             FLASH_CTRL_CONTROL_OP_FIELD, operation);
  control = bitfield_field32_write(control, FLASH_CTRL_CONTROL_NUM_FIELD, word_count - 1);
  control = bitfield_bit32_write(control, FLASH_CTRL_CONTROL_START_BIT, true);
  mmio_region_write32(regs, FLASH_CTRL_CONTROL_REG_OFFSET, control);
  return HAL_OK;
}

static HAL_StatusTypeDef finish_operation(mmio_region_t regs) {
  const uint32_t done = 1u << FLASH_CTRL_OP_STATUS_DONE_BIT;
  const HAL_StatusTypeDef status = hal_wait_bits(regs, FLASH_CTRL_OP_STATUS_REG_OFFSET, done, done, 0);
  if (status != HAL_OK) {
    return status;
  }
  const uint32_t result = mmio_region_read32(regs, FLASH_CTRL_OP_STATUS_REG_OFFSET);
  mmio_region_write32(regs, FLASH_CTRL_OP_STATUS_REG_OFFSET, 0);
  return bitfield_bit32_read(result, FLASH_CTRL_OP_STATUS_ERR_BIT) ? HAL_ERROR : HAL_OK;
}

HAL_StatusTypeDef HAL_FLASH_ErasePage(const FLASH_HandleTypeDef *flash, uintptr_t address) {
  if (flash == NULL || flash->Instance == 0 || address % CCCD_FLASH_PAGE_SIZE != 0 ||
      !valid_range(address, CCCD_FLASH_PAGE_SIZE / sizeof(uint32_t))) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(flash->Instance);
  const HAL_StatusTypeDef status = start_operation(regs, address, FLASH_CTRL_CONTROL_OP_VALUE_ERASE, 1);
  return status == HAL_OK ? finish_operation(regs) : status;
}

HAL_StatusTypeDef HAL_FLASH_Program(const FLASH_HandleTypeDef *flash, uintptr_t address,
                                    const uint32_t *words, size_t word_count) {
  if (flash == NULL || flash->Instance == 0 || words == NULL || !valid_range(address, word_count)) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(flash->Instance);
  const uint32_t fifo_full = 1u << FLASH_CTRL_STATUS_PROG_FULL_BIT;
  const size_t window = FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES;
  while (word_count != 0) {
    // A program command may cover only one hardware program window.
    const size_t available = (window - address % window) / sizeof(uint32_t);
    const size_t chunk = word_count < available ? word_count : available;
    HAL_StatusTypeDef status = start_operation(regs, address, FLASH_CTRL_CONTROL_OP_VALUE_PROG, chunk);
    if (status != HAL_OK) {
      return status;
    }
    for (size_t i = 0; i < chunk; ++i) {
      status = hal_wait_bits(regs, FLASH_CTRL_STATUS_REG_OFFSET, fifo_full, 0, 0);
      if (status != HAL_OK) {
        return status;
      }
      mmio_region_write32(regs, FLASH_CTRL_PROG_FIFO_REG_OFFSET, words[i]);
    }
    status = finish_operation(regs);
    if (status != HAL_OK) {
      return status;
    }
    address += chunk * sizeof(uint32_t);
    words += chunk;
    word_count -= chunk;
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_FLASH_Read(const FLASH_HandleTypeDef *flash, uintptr_t address,
                                 uint32_t *words, size_t word_count) {
  if (flash == NULL || flash->Instance == 0 || words == NULL || !valid_range(address, word_count)) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(flash->Instance);
  const uint32_t fifo_empty = 1u << FLASH_CTRL_STATUS_RD_EMPTY_BIT;
  while (word_count != 0) {
    const size_t available = (CCCD_FLASH_PAGE_SIZE - address % CCCD_FLASH_PAGE_SIZE) /
                             sizeof(uint32_t);
    const size_t chunk = word_count < available ? word_count : available;
    HAL_StatusTypeDef status = start_operation(regs, address, FLASH_CTRL_CONTROL_OP_VALUE_READ, chunk);
    if (status != HAL_OK) {
      return status;
    }
    for (size_t i = 0; i < chunk; ++i) {
      status = hal_wait_bits(regs, FLASH_CTRL_STATUS_REG_OFFSET, fifo_empty, 0, 0);
      if (status != HAL_OK) {
        return status;
      }
      words[i] = mmio_region_read32(regs, FLASH_CTRL_RD_FIFO_REG_OFFSET);
    }
    status = finish_operation(regs);
    if (status != HAL_OK) {
      return status;
    }
    address += chunk * sizeof(uint32_t);
    words += chunk;
    word_count -= chunk;
  }
  return HAL_OK;
}
