#include "cccd_hal_otbn.h"

#include "cccd_hal_internal.h"
#include "hw/top/otbn_regs.h"

// OpenTitan otbn_pkg encodings for the command and status registers.
enum {
  kOtbnCmdExecute = 0xd8,
  kOtbnStatusIdle = 0x00,
  kOtbnStatusLocked = 0xff,
};

static HAL_StatusTypeDef wait_idle(mmio_region_t regs) {
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    const uint32_t status = mmio_region_read32(regs, OTBN_STATUS_REG_OFFSET);
    if (status == kOtbnStatusIdle) {
      return HAL_OK;
    }
    if (status == kOtbnStatusLocked) {
      return HAL_ERROR;
    }
  }
  return HAL_TIMEOUT;
}

static void write_words(mmio_region_t regs, ptrdiff_t offset, const uint32_t *words,
                        size_t word_count) {
  for (size_t i = 0; i < word_count; ++i) {
    mmio_region_write32(regs, offset + i * sizeof(uint32_t), words[i]);
  }
}

HAL_StatusTypeDef HAL_OTBN_Load(const OTBN_HandleTypeDef *otbn, const uint32_t *imem,
                                size_t imem_words, const uint32_t *dmem, size_t dmem_words) {
  if (otbn == NULL || otbn->Instance == 0 || imem == NULL || imem_words == 0 ||
      imem_words > OTBN_IMEM_SIZE_WORDS || dmem_words > OTBN_DMEM_SIZE_WORDS ||
      (dmem == NULL && dmem_words != 0)) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(otbn->Instance);
  const HAL_StatusTypeDef status = wait_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  write_words(regs, OTBN_IMEM_REG_OFFSET, imem, imem_words);
  write_words(regs, OTBN_DMEM_REG_OFFSET, dmem, dmem_words);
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
  const mmio_region_t regs = mmio_region_from_addr(otbn->Instance);
  const HAL_StatusTypeDef status = wait_idle(regs);
  if (status == HAL_OK) {
    write_words(regs, OTBN_DMEM_REG_OFFSET + offset, words, word_count);
  }
  return status;
}

HAL_StatusTypeDef HAL_OTBN_ReadData(const OTBN_HandleTypeDef *otbn, size_t offset,
                                    uint32_t *words, size_t word_count) {
  if (otbn == NULL || otbn->Instance == 0 || words == NULL ||
      !valid_data_range(offset, word_count)) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(otbn->Instance);
  const HAL_StatusTypeDef status = wait_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  for (size_t i = 0; i < word_count; ++i) {
    words[i] = mmio_region_read32(regs, OTBN_DMEM_REG_OFFSET + offset + i * sizeof(uint32_t));
  }
  return HAL_OK;
}

HAL_StatusTypeDef HAL_OTBN_Execute(const OTBN_HandleTypeDef *otbn) {
  if (otbn == NULL || otbn->Instance == 0) {
    return HAL_ERROR;
  }
  const mmio_region_t regs = mmio_region_from_addr(otbn->Instance);
  HAL_StatusTypeDef status = wait_idle(regs);
  if (status != HAL_OK) {
    return status;
  }
  const uint32_t done = 1u << OTBN_INTR_STATE_DONE_BIT;
  mmio_region_write32(regs, OTBN_INTR_STATE_REG_OFFSET, done);
  mmio_region_write32(regs, OTBN_CMD_REG_OFFSET, kOtbnCmdExecute);
  for (unsigned i = 0; i < kHalPollLimit; ++i) {
    if (mmio_region_read32(regs, OTBN_STATUS_REG_OFFSET) == kOtbnStatusLocked) {
      return HAL_ERROR;
    }
    if ((mmio_region_read32(regs, OTBN_INTR_STATE_REG_OFFSET) & done) != 0) {
      status = wait_idle(regs);
      if (status != HAL_OK) {
        return status;
      }
      return mmio_region_read32(regs, OTBN_ERR_BITS_REG_OFFSET) == 0 ? HAL_OK : HAL_ERROR;
    }
  }
  return HAL_TIMEOUT;
}
