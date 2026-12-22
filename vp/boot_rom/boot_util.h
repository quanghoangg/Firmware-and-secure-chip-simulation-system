#ifndef CCCD_BOOT_UTIL_H_
#define CCCD_BOOT_UTIL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_types.h"

/* Multi-bit boolean with Hamming distance 32 for fault-injection resistance. */
typedef uint32_t hardened_bool_t;

#define kHardenedBoolTrue  ((hardened_bool_t)0x739A5C63u)
#define kHardenedBoolFalse ((hardened_bool_t)0x8C65A39Cu)

static inline bool hardened_is_true(hardened_bool_t value) {
  return value == kHardenedBoolTrue;
}

uint32_t boot_load_le32(const uint8_t *bytes);
uint32_t boot_crc32_update(uint32_t crc, const uint8_t *data, size_t len);
uint32_t boot_crc32(const uint8_t *data, size_t len);

void boot_scrub_words(uint32_t *buf, size_t count);
hardened_bool_t boot_consttime_equal_u32(const uint32_t *a, const uint32_t *b, size_t count);
void boot_random_jitter(uint32_t seed);
bool boot_wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value,
                    uint32_t errors, uint32_t limit);
uint64_t boot_read_mcycle64(void);

#endif /* CCCD_BOOT_UTIL_H_ */
