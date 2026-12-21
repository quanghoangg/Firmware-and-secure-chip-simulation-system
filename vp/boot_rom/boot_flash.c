#include "boot_flash.h"

#include <stddef.h>

#include "cccd.h"

enum {
  kFlashPollLimit = 200000u,
  kFlashEmptyWord = 0xFFFFFFFFu,
};

_Static_assert(CCCD_FLASH_PAGE_SIZE == FLASH_CTRL_PARAM_BYTES_PER_PAGE,
               "Flash page geometry must match flash_ctrl");
_Static_assert(CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE <= FLASH_CTRL_MP_REGION_SIZE_MASK,
               "Flash region zero must cover the entire flash");

static uint32_t load_le32(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
         ((uint32_t)bytes[3] << 24);
}

static bool flash_wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value) {
  for (unsigned i = 0; i < kFlashPollLimit; ++i) {
    if ((*reg & mask) == value) {
      return true;
    }
  }
  return false;
}

static bool flash_wait_idle(void) {
  return flash_wait_bits(&FLASH_CTRL->CTRL_REGWEN, FLASH_CTRL_CTRL_REGWEN_EN,
                         FLASH_CTRL_CTRL_REGWEN_EN);
}

static uint32_t flash_region0_bounds(void) {
  return CCCD_FIELD_PREP(FLASH_CTRL_MP_REGION_SIZE_MASK,
                         FLASH_CTRL_MP_REGION_SIZE_POS,
                         CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE);
}

static uint32_t flash_region0_config(bool prog_en, bool erase_en) {
  uint32_t config = FLASH_CTRL_MP_REGION_CFG_RESVAL;
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_RD_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_RD_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_PROG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_PROG_EN_POS,
                          prog_en ? CCCD_MUBI4_TRUE : CCCD_MUBI4_FALSE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_ERASE_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_ERASE_EN_POS,
                          erase_en ? CCCD_MUBI4_TRUE : CCCD_MUBI4_FALSE);
  return config;
}

static bool flash_start_op(uint32_t offset, uint32_t op, uint32_t word_count) {
  if (word_count == 0u || !flash_wait_idle()) {
    return false;
  }
  FLASH_CTRL->OP_STATUS = 0u;
  FLASH_CTRL->ADDR = offset;

  uint32_t control = CCCD_FIELD_SET(FLASH_CTRL_CONTROL_RESVAL,
                                    FLASH_CTRL_CONTROL_OP_MASK,
                                    FLASH_CTRL_CONTROL_OP_POS, op);
  control = CCCD_FIELD_SET(control, FLASH_CTRL_CONTROL_NUM_MASK,
                           FLASH_CTRL_CONTROL_NUM_POS, word_count - 1u);
  control |= FLASH_CTRL_CONTROL_START;
  FLASH_CTRL->CONTROL = control;
  return true;
}

static bool flash_finish_op(void) {
  if (!flash_wait_bits(&FLASH_CTRL->OP_STATUS, FLASH_CTRL_OP_STATUS_DONE,
                       FLASH_CTRL_OP_STATUS_DONE)) {
    return false;
  }
  const uint32_t result = FLASH_CTRL->OP_STATUS;
  FLASH_CTRL->OP_STATUS = 0u;
  return (result & FLASH_CTRL_OP_STATUS_ERR) == 0u;
}

bool boot_flash_init(void) {
  if ((FLASH_CTRL->STATUS & FLASH_CTRL_STATUS_INITIALIZED) == 0u) {
    FLASH_CTRL->INIT = FLASH_CTRL_INIT_VAL;
    if (!flash_wait_bits(&FLASH_CTRL->STATUS, FLASH_CTRL_STATUS_INITIALIZED,
                         FLASH_CTRL_STATUS_INITIALIZED)) {
      return false;
    }
  }

  FLASH_CTRL->DEFAULT_REGION = CCCD_FIELD_SET(
      FLASH_CTRL_DEFAULT_REGION_RESVAL,
      FLASH_CTRL_DEFAULT_REGION_RD_EN_MASK,
      FLASH_CTRL_DEFAULT_REGION_RD_EN_POS,
      CCCD_MUBI4_TRUE);
  return true;
}

bool boot_flash_set_access(boot_flash_access_t access) {
  bool prog_en = false;
  bool erase_en = false;
  switch (access) {
    case kBootFlashAccessReadOnly:
      break;
    case kBootFlashAccessProgramOnly:
      prog_en = true;
      break;
    case kBootFlashAccessReadWrite:
      prog_en = true;
      erase_en = true;
      break;
    default:
      return false;
  }

  if (!flash_wait_idle()) {
    return false;
  }
  if ((FLASH_CTRL->REGION_CFG_REGWEN[0] & FLASH_CTRL_REGION_CFG_REGWEN_EN) == 0u) {
    return false;
  }

  FLASH_CTRL->MP_REGION[0] = flash_region0_bounds();
  FLASH_CTRL->MP_REGION_CFG[0] = flash_region0_config(prog_en, erase_en);
  return true;
}

bool boot_flash_lock_readonly(void) {
  if (!flash_wait_idle()) {
    return false;
  }
  // Region 0 has highest priority. Leave program/erase disabled across all pages
  // (including the manifest) and lock both region and bank erase config registers.
  const uint32_t bounds = flash_region0_bounds();
  const uint32_t config = flash_region0_config(false, false);

  FLASH_CTRL->MP_REGION[0] = bounds;
  FLASH_CTRL->MP_REGION_CFG[0] = config;
  FLASH_CTRL->REGION_CFG_REGWEN[0] = 0u;
  FLASH_CTRL->BANK_CFG_REGWEN = 0u;

  return FLASH_CTRL->MP_REGION[0] == bounds &&
         FLASH_CTRL->MP_REGION_CFG[0] == config &&
         FLASH_CTRL->REGION_CFG_REGWEN[0] == 0u &&
         FLASH_CTRL->BANK_CFG_REGWEN == 0u &&
         FLASH_CTRL->MP_BANK_CFG_SHADOWED == 0u;
}

bool boot_flash_erase_page(uint32_t offset) {
  if (offset >= CCCD_FLASH_SIZE || (offset % CCCD_FLASH_PAGE_SIZE) != 0u) {
    return false;
  }
  return flash_start_op(offset, FLASH_CTRL_CONTROL_OP_ERASE, 1u) && flash_finish_op();
}

bool boot_flash_program(uint32_t offset, const uint8_t *data, uint32_t byte_len) {
  if (data == NULL || (offset % sizeof(uint32_t)) != 0u || byte_len < sizeof(uint32_t) ||
      (byte_len % sizeof(uint32_t)) != 0u || offset > CCCD_FLASH_SIZE ||
      byte_len > CCCD_FLASH_SIZE - offset) {
    return false;
  }

  const uint32_t window = FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES;
  uint32_t words_remaining = byte_len / sizeof(uint32_t);
  const uint8_t *cursor = data;

  while (words_remaining != 0u) {
    const uint32_t available = (window - (offset % window)) / sizeof(uint32_t);
    const uint32_t chunk = words_remaining < available ? words_remaining : available;
    if (!flash_start_op(offset, FLASH_CTRL_CONTROL_OP_PROG, chunk)) {
      return false;
    }
    for (uint32_t i = 0; i < chunk; ++i) {
      if (!flash_wait_bits(&FLASH_CTRL->STATUS, FLASH_CTRL_STATUS_PROG_FULL, 0u)) {
        return false;
      }
      FLASH_CTRL->PROG_FIFO = load_le32(cursor);
      cursor += sizeof(uint32_t);
    }
    if (!flash_finish_op()) {
      return false;
    }
    offset += chunk * sizeof(uint32_t);
    words_remaining -= chunk;
  }
  return true;
}

uint32_t boot_flash_read_word(uint32_t offset) {
  if ((offset % sizeof(uint32_t)) != 0u || offset > CCCD_FLASH_SIZE - sizeof(uint32_t)) {
    return kFlashEmptyWord;
  }
  return *(volatile const uint32_t *)(uintptr_t)(CCCD_FLASH_BASE + offset);
}

void boot_flash_enable_exec(void) {
  FLASH_CTRL->EXEC = FLASH_CTRL_PARAM_EXEC_EN;
  __asm__ volatile("fence.i" ::: "memory");
}
