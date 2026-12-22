#include "boot_util.h"

enum {
  kCrc32PolyReflected = 0xEDB88320u,
  kJitterMask         = 0xFFu,
};

uint32_t boot_load_le32(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

uint32_t boot_crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8u; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1u) != 0u ? kCrc32PolyReflected : 0u);
    }
  }
  return crc;
}

uint32_t boot_crc32(const uint8_t *data, size_t len) {
  return boot_crc32_update(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

void boot_scrub_words(uint32_t *buf, size_t count) {
  volatile uint32_t *p = buf;
  for (size_t i = 0; i < count; ++i) {
    p[i] = 0u;
  }
}

hardened_bool_t boot_consttime_equal_u32(const uint32_t *a, const uint32_t *b, size_t count) {
  uint32_t diff = 0u;
  for (size_t i = 0; i < count; ++i) {
    diff |= a[i] ^ b[i];
  }
  return diff == 0u ? kHardenedBoolTrue : kHardenedBoolFalse;
}

void boot_random_jitter(uint32_t seed) {
  uint32_t delay = seed & kJitterMask;
  while (delay-- != 0u) {
    __asm__ volatile("nop");
  }
}

bool boot_wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value,
                    uint32_t errors, uint32_t limit) {
  for (uint32_t i = 0; i < limit; ++i) {
    const uint32_t state = *reg;
    if ((state & errors) != 0u) {
      return false;
    }
    if ((state & mask) == value) {
      return true;
    }
  }
  return false;
}

uint64_t boot_read_mcycle64(void) {
  uint32_t hi1, lo, hi2;
  do {
    __asm__ volatile("csrr %0, mcycleh" : "=r"(hi1));
    __asm__ volatile("csrr %0, mcycle" : "=r"(lo));
    __asm__ volatile("csrr %0, mcycleh" : "=r"(hi2));
  } while (hi1 != hi2);
  return ((uint64_t)hi1 << 32) | lo;
}
