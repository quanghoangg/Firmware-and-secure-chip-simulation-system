#ifndef CCCD_BOOT_RNG_H_
#define CCCD_BOOT_RNG_H_

#include <stdbool.h>
#include <stdint.h>

enum {
  kBootRngBlockWords = 4u,
  kBootRngBlocks     = 3u,
  kBootRngTotalWords = kBootRngBlockWords * kBootRngBlocks,
};

/* Generates kBootRngTotalWords of fresh randomness and resets the RNG peripheral. */
bool boot_rng_generate_words(uint32_t words[kBootRngTotalWords]);

/* Restores RNG hardware back to disabled reset state. */
void boot_rng_clear(void);

#endif /* CCCD_BOOT_RNG_H_ */
