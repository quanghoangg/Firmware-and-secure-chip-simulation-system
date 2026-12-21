#ifndef CCCD_BOOT_FLASH_H_
#define CCCD_BOOT_FLASH_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum {
  kBootFlashAccessReadOnly = 0,
  kBootFlashAccessProgramOnly = 1,
  kBootFlashAccessReadWrite = 2,
} boot_flash_access_t;

// Initializes flash_ctrl and enables reads on the default region.
bool boot_flash_init(void);

// Updates MP_REGION[0] across the full flash according to the requested access.
// Fails if CTRL_REGWEN times out or REGION_CFG_REGWEN[0] is already locked.
bool boot_flash_set_access(boot_flash_access_t access);

// Configures MP_REGION[0] read-only across the full flash, locks both
// REGION_CFG_REGWEN[0] and BANK_CFG_REGWEN, and verifies register readback.
bool boot_flash_lock_readonly(void);

// Erases a single page-aligned flash offset in [0, CCCD_FLASH_SIZE).
bool boot_flash_erase_page(uint32_t offset);

// Programs word-aligned bytes into flash, splitting across program-window
// boundaries. offset and byte_len must be 4-byte aligned and within flash.
bool boot_flash_program(uint32_t offset, const uint8_t *data, uint32_t byte_len);

// Reads a 32-bit word from flash (returns 0xFFFFFFFFu on invalid offset).
uint32_t boot_flash_read_word(uint32_t offset);

// Enables instruction fetch from flash and synchronizes the instruction stream.
void boot_flash_enable_exec(void);

#endif /* CCCD_BOOT_FLASH_H_ */
