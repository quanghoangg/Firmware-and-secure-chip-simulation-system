#include "cccd_hal_flash.h"

#include "cccd_hal_internal.h"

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

static HAL_StatusTypeDef wait_for_idle(const FLASH_CTRL_TypeDef *regs) {
  const uint32_t ready = CCCD_BIT(FLASH_CTRL_CTRL_REGWEN_EN_BIT);
  return hal_wait_bits(&regs->CTRL_REGWEN, ready, ready, 0u);
}

HAL_StatusTypeDef HAL_FLASH_Init(const FLASH_HandleTypeDef *flash) {
  if (flash == NULL || flash->Instance == 0) {
    return HAL_ERROR;
  }
  FLASH_CTRL_TypeDef *const regs = (FLASH_CTRL_TypeDef *)flash->Instance;
  const uint32_t initialized = CCCD_BIT(FLASH_CTRL_STATUS_INITIALIZED_BIT);
  if ((regs->STATUS & initialized) == 0u) {
    regs->INIT = CCCD_BIT(FLASH_CTRL_INIT_VAL_BIT);
  }
  return hal_wait_bits(&regs->STATUS, initialized, initialized, 0u);
}

HAL_StatusTypeDef HAL_FLASH_ConfigureDataRegion(const FLASH_HandleTypeDef *flash,
                                                unsigned region_index, uintptr_t address,
                                                size_t page_count, bool writable) {
  if (flash == NULL || flash->Instance == 0 || region_index >= FLASH_CTRL_PARAM_NUM_REGIONS ||
      address % CCCD_FLASH_PAGE_SIZE != 0 || page_count > CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE ||
      !valid_range(address, page_count * (CCCD_FLASH_PAGE_SIZE / sizeof(uint32_t)))) {
    return HAL_ERROR;
  }
  FLASH_CTRL_TypeDef *const regs = (FLASH_CTRL_TypeDef *)flash->Instance;
  HAL_StatusTypeDef status = wait_for_idle(regs);
  if (status != HAL_OK) {
    return status;
  }

  if ((regs->REGION_CFG_REGWEN[region_index] &
       CCCD_BIT(FLASH_CTRL_REGION_CFG_REGWEN_EN_BIT)) == 0u) {
    return HAL_ERROR;
  }

  const uint32_t page = (uint32_t)((address - CCCD_FLASH_BASE) / CCCD_FLASH_PAGE_SIZE);
  const uint32_t bounds =
      CCCD_FIELD_PREP(FLASH_CTRL_MP_REGION_BASE_MASK, FLASH_CTRL_MP_REGION_BASE_SHIFT, page) |
      CCCD_FIELD_PREP(FLASH_CTRL_MP_REGION_SIZE_MASK, FLASH_CTRL_MP_REGION_SIZE_SHIFT,
                      (uint32_t)page_count);

  const uint32_t write_enable = writable ? CCCD_MUBI4_TRUE : CCCD_MUBI4_FALSE;
  uint32_t config = FLASH_CTRL_MP_REGION_CFG_RESVAL;
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_EN_SHIFT, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_RD_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_RD_EN_SHIFT, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_PROG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_PROG_EN_SHIFT, write_enable);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_ERASE_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_ERASE_EN_SHIFT, write_enable);

  regs->MP_REGION[region_index] = bounds;
  regs->MP_REGION_CFG[region_index] = config;
  return HAL_OK;
}

static HAL_StatusTypeDef start_operation(FLASH_CTRL_TypeDef *regs, uintptr_t address,
                                         uint32_t operation, size_t word_count) {
  HAL_StatusTypeDef status = wait_for_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  regs->OP_STATUS = 0u;
  regs->ADDR = (uint32_t)(address - CCCD_FLASH_BASE);
  uint32_t control = CCCD_FIELD_SET(FLASH_CTRL_CONTROL_RESVAL,
                                    FLASH_CTRL_CONTROL_OP_MASK,
                                    FLASH_CTRL_CONTROL_OP_SHIFT, operation);
  control = CCCD_FIELD_SET(control, FLASH_CTRL_CONTROL_NUM_MASK,
                           FLASH_CTRL_CONTROL_NUM_SHIFT, (uint32_t)(word_count - 1));
  control |= CCCD_BIT(FLASH_CTRL_CONTROL_START_BIT);
  regs->CONTROL = control;
  return HAL_OK;
}

static HAL_StatusTypeDef finish_operation(FLASH_CTRL_TypeDef *regs) {
  const uint32_t done = CCCD_BIT(FLASH_CTRL_OP_STATUS_DONE_BIT);
  const HAL_StatusTypeDef status = hal_wait_bits(&regs->OP_STATUS, done, done, 0u);
  if (status != HAL_OK) {
    return status;
  }
  const uint32_t result = regs->OP_STATUS;
  regs->OP_STATUS = 0u;
  return (result & CCCD_BIT(FLASH_CTRL_OP_STATUS_ERR_BIT)) != 0u ? HAL_ERROR : HAL_OK;
}

HAL_StatusTypeDef HAL_FLASH_ErasePage(const FLASH_HandleTypeDef *flash, uintptr_t address) {
  if (flash == NULL || flash->Instance == 0 || address % CCCD_FLASH_PAGE_SIZE != 0 ||
      !valid_range(address, CCCD_FLASH_PAGE_SIZE / sizeof(uint32_t))) {
    return HAL_ERROR;
  }
  FLASH_CTRL_TypeDef *const regs = (FLASH_CTRL_TypeDef *)flash->Instance;
  const HAL_StatusTypeDef status = start_operation(regs, address, FLASH_CTRL_CONTROL_OP_ERASE, 1);
  return status == HAL_OK ? finish_operation(regs) : status;
}

HAL_StatusTypeDef HAL_FLASH_Program(const FLASH_HandleTypeDef *flash, uintptr_t address,
                                    const uint32_t *words, size_t word_count) {
  if (flash == NULL || flash->Instance == 0 || words == NULL || !valid_range(address, word_count)) {
    return HAL_ERROR;
  }
  FLASH_CTRL_TypeDef *const regs = (FLASH_CTRL_TypeDef *)flash->Instance;
  const uint32_t fifo_full = CCCD_BIT(FLASH_CTRL_STATUS_PROG_FULL_BIT);
  const size_t window = FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES;
  while (word_count != 0) {
    // A program command may cover only one hardware program window.
    const size_t available = (window - address % window) / sizeof(uint32_t);
    const size_t chunk = word_count < available ? word_count : available;
    HAL_StatusTypeDef status = start_operation(regs, address, FLASH_CTRL_CONTROL_OP_PROG, chunk);
    if (status != HAL_OK) {
      return status;
    }
    for (size_t i = 0; i < chunk; ++i) {
      status = hal_wait_bits(&regs->STATUS, fifo_full, 0u, 0u);
      if (status != HAL_OK) {
        return status;
      }
      regs->PROG_FIFO = words[i];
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
  FLASH_CTRL_TypeDef *const regs = (FLASH_CTRL_TypeDef *)flash->Instance;
  const uint32_t fifo_empty = CCCD_BIT(FLASH_CTRL_STATUS_RD_EMPTY_BIT);
  while (word_count != 0) {
    const size_t available = (CCCD_FLASH_PAGE_SIZE - address % CCCD_FLASH_PAGE_SIZE) /
                             sizeof(uint32_t);
    const size_t chunk = word_count < available ? word_count : available;
    HAL_StatusTypeDef status = start_operation(regs, address, FLASH_CTRL_CONTROL_OP_READ, chunk);
    if (status != HAL_OK) {
      return status;
    }
    for (size_t i = 0; i < chunk; ++i) {
      status = hal_wait_bits(&regs->STATUS, fifo_empty, 0u, 0u);
      if (status != HAL_OK) {
        return status;
      }
      words[i] = regs->RD_FIFO;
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
