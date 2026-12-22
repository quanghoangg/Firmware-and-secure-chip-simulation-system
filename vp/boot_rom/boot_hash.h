#ifndef CCCD_BOOT_HASH_H_
#define CCCD_BOOT_HASH_H_

#include <stdbool.h>
#include <stdint.h>

enum {
  kBootSha256Words = 8u,
};

/* Computes SHA-256(flash[0..image_bytes-1] || header[0..header_bytes-1]) in LE word order. */
bool boot_hash_sha256_image(const volatile uint8_t *header, uint32_t header_bytes,
                            uint32_t image_bytes, uint32_t digest[kBootSha256Words]);

/* Restores the SHA-256 hardware block to a clean reset state. */
void boot_hash_clear(void);

#endif /* CCCD_BOOT_HASH_H_ */
