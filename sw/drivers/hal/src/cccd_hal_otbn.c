#include "cccd_hal_otbn.h"

#include "cccd_hal_internal.h"

static HAL_StatusTypeDef wait_idle(const OTBN_TypeDef *regs) {
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = regs->STATUS;
    if (status == OTBN_STATUS_IDLE) {
      return HAL_OK;
    }
    if (status == OTBN_STATUS_LOCKED) {
      return HAL_ERROR;
    }
  }
  return HAL_TIMEOUT;
}

static void write_words(__IO uint32_t *dst, const uint32_t *words, size_t word_count) {
  for (size_t i = 0; i < word_count; ++i) {
    dst[i] = words[i];
  }
}

HAL_StatusTypeDef HAL_OTBN_Load(const OTBN_HandleTypeDef *otbn, const uint32_t *imem,
                                size_t imem_words, const uint32_t *dmem, size_t dmem_words) {
  if (otbn == NULL || otbn->Instance == 0 || imem == NULL || imem_words == 0 ||
      imem_words > OTBN_IMEM_SIZE_WORDS || dmem_words > OTBN_DMEM_SIZE_WORDS ||
      (dmem == NULL && dmem_words != 0)) {
    return HAL_ERROR;
  }
  OTBN_TypeDef *const regs = (OTBN_TypeDef *)otbn->Instance;
  const HAL_StatusTypeDef status = wait_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  write_words(regs->IMEM, imem, imem_words);
  write_words(regs->DMEM, dmem, dmem_words);
  return HAL_OK;
}

static bool valid_data_range(size_t offset, size_t word_count) {
  return offset < OTBN_DMEM_SIZE_BYTES && offset % sizeof(uint32_t) == 0 &&
         word_count <= (OTBN_DMEM_SIZE_BYTES - offset) / sizeof(uint32_t);
}

HAL_StatusTypeDef HAL_OTBN_WriteData(const OTBN_HandleTypeDef *otbn, size_t offset,
                                     const uint32_t *words, size_t word_count) {
  if (otbn == NULL || otbn->Instance == 0 || words == NULL ||
      !valid_data_range(offset, word_count)) {
    return HAL_ERROR;
  }
  OTBN_TypeDef *const regs = (OTBN_TypeDef *)otbn->Instance;
  const HAL_StatusTypeDef status = wait_idle(regs);
  if (status == HAL_OK) {
    write_words(&regs->DMEM[offset / sizeof(uint32_t)], words, word_count);
  }
  return status;
}

HAL_StatusTypeDef HAL_OTBN_ReadData(const OTBN_HandleTypeDef *otbn, size_t offset,
                                    uint32_t *words, size_t word_count) {
  if (otbn == NULL || otbn->Instance == 0 || words == NULL ||
      !valid_data_range(offset, word_count)) {
    return HAL_ERROR;
  }
  OTBN_TypeDef *const regs = (OTBN_TypeDef *)otbn->Instance;
  const HAL_StatusTypeDef status = wait_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  const size_t base = offset / sizeof(uint32_t);
  for (size_t i = 0; i < word_count; ++i) {
    words[i] = regs->DMEM[base + i];
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_OTBN_Execute(const OTBN_HandleTypeDef *otbn) {
  if (otbn == NULL || otbn->Instance == 0) {
    return HAL_ERROR;
  }
  OTBN_TypeDef *const regs = (OTBN_TypeDef *)otbn->Instance;
  HAL_StatusTypeDef status = wait_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  const uint32_t done = CCCD_BIT(OTBN_INTR_DONE_BIT);
  regs->INTR_STATE = done;
  regs->CMD = OTBN_CMD_EXECUTE;
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    if (regs->STATUS == OTBN_STATUS_LOCKED) {
      return HAL_ERROR;
    }
    if ((regs->INTR_STATE & done) != 0u) {
      status = wait_idle(regs);
      if (status != HAL_OK) {
        return status;
      }
      return regs->ERR_BITS == 0u ? HAL_OK : HAL_ERROR;
    }
  }
  return HAL_TIMEOUT;
}
