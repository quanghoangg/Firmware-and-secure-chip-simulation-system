#include "boot_hash.h"

#include "boot_util.h"
#include "cccd.h"

enum {
  kHashPollLimit = 200000u,
};

bool boot_hash_sha256_image(const volatile uint8_t *header, uint32_t header_bytes,
                            uint32_t image_bytes, uint32_t digest[kBootSha256Words]) {
  if (!boot_wait_bits(&HMAC->STATUS, HMAC_STATUS_HMAC_IDLE, HMAC_STATUS_HMAC_IDLE,
                      0u, kHashPollLimit)) {
    return false;
  }

  HMAC->INTR_STATE = HMAC_INTR_HMAC_DONE | HMAC_INTR_HMAC_ERR;
  HMAC->CFG = CCCD_FIELD_SET(HMAC_CFG_RESVAL, HMAC_CFG_DIGEST_SIZE_MASK,
                             HMAC_CFG_DIGEST_SIZE_POS, HMAC_CFG_DIGEST_SIZE_SHA2_256) |
              HMAC_CFG_SHA_EN;
  HMAC->CMD = HMAC_CMD_HASH_START;

  const volatile uint8_t *const firmware = (const volatile uint8_t *)(uintptr_t)CCCD_FLASH_BASE;
  for (uint32_t i = 0; i < image_bytes; ++i) {
    HMAC->MSG_FIFO_BYTE[0] = firmware[i];
  }
  for (uint32_t i = 0; i < header_bytes; ++i) {
    HMAC->MSG_FIFO_BYTE[0] = header[i];
  }

  HMAC->CMD = HMAC_CMD_HASH_PROCESS;
  const bool ok = boot_wait_bits(&HMAC->INTR_STATE, HMAC_INTR_HMAC_DONE, HMAC_INTR_HMAC_DONE,
                                 HMAC_INTR_HMAC_ERR, kHashPollLimit);
  if (ok) {
    // SHA-256 outputs big-endian words; ECDSA and Montgomery expect low word first.
    for (unsigned i = 0; i < kBootSha256Words; ++i) {
      digest[i] = HMAC->DIGEST[kBootSha256Words - 1u - i];
    }
    HMAC->INTR_STATE = HMAC_INTR_HMAC_DONE;
  }

  boot_hash_clear();
  return ok;
}

void boot_hash_clear(void) {
  HMAC->CFG = HMAC_CFG_RESVAL;
  HMAC->INTR_STATE = HMAC_INTR_HMAC_DONE | HMAC_INTR_HMAC_ERR;
}
