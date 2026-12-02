#ifndef HONHON_HAL_CSRNG_COMMAND_H_
#define HONHON_HAL_CSRNG_COMMAND_H_

#include <stdint.h>

#include "sw/device/lib/base/multibits.h"

enum {
  kCsrngInstantiate = 1,
  kCsrngReseed = 2,
  kCsrngGenerate = 3,
  kCsrngUninstantiate = 5,
  kCsrngMaxGenerateBlocks = 0xfff,
};

// FLAG0 false selects entropy_src for instantiate/reseed. CLEN is zero.
static inline uint32_t csrng_command(uint32_t command, uint32_t generate_blocks) {
  return (generate_blocks << 12) | ((uint32_t)kMultiBitBool4False << 8) | command;
}

#endif
