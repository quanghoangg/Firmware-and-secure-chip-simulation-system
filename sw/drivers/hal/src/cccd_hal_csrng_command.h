#ifndef CCCD_HAL_CSRNG_COMMAND_H_
#define CCCD_HAL_CSRNG_COMMAND_H_

#include "cccd_types.h"

enum {
  kCsrngInstantiate = 1,
  kCsrngReseed = 2,
  kCsrngGenerate = 3,
  kCsrngUninstantiate = 5,
  kCsrngMaxGenerateBlocks = 0xfff,
};

// FLAG0 false selects entropy_src for instantiate/reseed. CLEN is zero.
static inline uint32_t csrng_command(uint32_t command, uint32_t generate_blocks) {
  return (generate_blocks << 12) | (CCCD_MUBI4_FALSE << 8) | command;
}

#endif
