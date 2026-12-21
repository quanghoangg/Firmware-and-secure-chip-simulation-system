#include "secure_boot.h"

#include <stddef.h>
#include <stdint.h>

#include "boot_ecdsa_p256.h"
#include "boot_flash.h"
#include "boot_key.h"
#include "boot_uart.h"
#include "cccd.h"

enum {
  kCsrngBlockWords = 4u,
  kCsrngBlocks = 3u,  // 3 * 4 = 12 words (8 for Jacobian lambda + jitter seeds).
  kCsrngTotalWords = kCsrngBlockWords * kCsrngBlocks,
  kCsrngInstantiate = 1u,
  kCsrngGenerate = 3u,
  kCsrngUninstantiate = 5u,

  kManifestOffset = CCCD_FLASH_SIZE - CCCD_FLASH_PAGE_SIZE,
  kVerifiedFlagOffset = kManifestOffset + 0x80u,
  kManifestMagic = 0x44434343u,  // "CCCD" as a little-endian word.
  kManifestVersion = 1u,
  kVerifiedMagic0 = 0x56455249u,  // "VERI"
  kVerifiedMagic1 = 0x46494544u,  // "FIED"

  kPollLimit = 200000u,
  kJitterMask = 0xFFu,

  // RISC-V PMP configuration bits (locked entries also apply in M-mode).
  kPmpCfgR = 0x01u,
  kPmpCfgX = 0x04u,
  kPmpCfgTor = 0x08u,
  kPmpCfgLock = 0x80u,
  kPmpCfgLockedTorRx = kPmpCfgLock | kPmpCfgTor | kPmpCfgX | kPmpCfgR,
  kPmpCfgLockedTorR = kPmpCfgLock | kPmpCfgTor | kPmpCfgR,
};

typedef struct {
  uint32_t magic;
  uint32_t format;
  uint32_t image_bytes;
  uint32_t entry_offset;
  uint32_t r[kBootP256Words];
  uint32_t s[kBootP256Words];
} manifest_t;

_Static_assert(__builtin_offsetof(manifest_t, r) == 16u && sizeof(manifest_t) == 80u,
               "Manifest layout must match sign_fw.py");
_Static_assert(kVerifiedFlagOffset >= kManifestOffset + sizeof(manifest_t),
               "VERIFIED flag must not overlap manifest");
_Static_assert((kVerifiedFlagOffset % FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES) == 0u,
               "VERIFIED flag must be aligned to flash program window");
_Static_assert(kVerifiedFlagOffset + 2u * sizeof(uint32_t) <= CCCD_FLASH_SIZE,
               "VERIFIED flag must fit inside flash");

static bool wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value, uint32_t errors) {
  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t state = *reg;
    if ((state & errors) != 0u) return false;
    if ((state & mask) == value) return true;
  }
  return false;
}

static void random_jitter(uint32_t seed) {
  uint32_t delay = seed & kJitterMask;
  while (delay-- != 0u) {
    __asm__ volatile("nop");
  }
}

static void scrub_words(uint32_t *buf, size_t count) {
  volatile uint32_t *p = buf;
  for (size_t i = 0; i < count; ++i) {
    p[i] = 0u;
  }
}

static uint64_t read_mcycle64(void) {
  uint32_t hi1, lo, hi2;
  do {
    __asm__ volatile("csrr %0, mcycleh" : "=r"(hi1));
    __asm__ volatile("csrr %0, mcycle" : "=r"(lo));
    __asm__ volatile("csrr %0, mcycleh" : "=r"(hi2));
  } while (hi1 != hi2);
  return ((uint64_t)hi1 << 32) | lo;
}

static void boot_progress(unsigned pct) {
  boot_uart1_log_progress("Verifying", pct);
}

static bool hash_image(const volatile uint8_t *header, uint32_t size,
                       uint32_t digest[kBootP256Words]) {
  if (!wait_bits(&HMAC->STATUS, HMAC_STATUS_HMAC_IDLE, HMAC_STATUS_HMAC_IDLE, 0u)) {
    return false;
  }
  HMAC->INTR_STATE = HMAC_INTR_HMAC_DONE | HMAC_INTR_HMAC_ERR;
  HMAC->CFG = CCCD_FIELD_SET(HMAC_CFG_RESVAL, HMAC_CFG_DIGEST_SIZE_MASK,
                             HMAC_CFG_DIGEST_SIZE_POS, HMAC_CFG_DIGEST_SIZE_SHA2_256) |
              HMAC_CFG_SHA_EN;
  HMAC->CMD = HMAC_CMD_HASH_START;

  const volatile uint8_t *const firmware = (const volatile uint8_t *)(uintptr_t)CCCD_FLASH_BASE;
  for (uint32_t i = 0; i < size; ++i) {
    HMAC->MSG_FIFO_BYTE[0] = firmware[i];
  }
  for (unsigned i = 0; i < __builtin_offsetof(manifest_t, r); ++i) {
    HMAC->MSG_FIFO_BYTE[0] = header[i];
  }

  HMAC->CMD = HMAC_CMD_HASH_PROCESS;
  const bool ok = wait_bits(&HMAC->INTR_STATE, HMAC_INTR_HMAC_DONE, HMAC_INTR_HMAC_DONE,
                            HMAC_INTR_HMAC_ERR);
  if (ok) {
    // SHA outputs most-significant word first; ECDSA/Montgomery uses low word first.
    for (unsigned i = 0; i < kBootP256Words; ++i) {
      digest[i] = HMAC->DIGEST[kBootP256Words - 1u - i];
    }
    HMAC->INTR_STATE = HMAC_INTR_HMAC_DONE;
  }
  HMAC->CFG = HMAC_CFG_RESVAL;
  return ok;
}

static uint32_t csrng_command(uint32_t op, uint32_t generate_blocks) {
  return (generate_blocks << 12) | (CCCD_MUBI4_FALSE << 8) | op;
}

static bool csrng_submit(uint32_t command) {
  if (!wait_bits(&CSRNG->SW_CMD_STS, CSRNG_SW_CMD_STS_CMD_RDY, CSRNG_SW_CMD_STS_CMD_RDY, 0u)) {
    return false;
  }
  CSRNG->CMD_REQ = command;
  return true;
}

static bool csrng_complete(void) {
  const uint32_t error = CSRNG_SW_CMD_STS_CMD_STS_MASK << CSRNG_SW_CMD_STS_CMD_STS_POS;
  return wait_bits(&CSRNG->SW_CMD_STS, CSRNG_SW_CMD_STS_CMD_ACK, CSRNG_SW_CMD_STS_CMD_ACK, error);
}

static bool csrng_wait_genbits(void) {
  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t cmd_sts = CSRNG->SW_CMD_STS;
    if ((cmd_sts & CSRNG_SW_CMD_STS_CMD_ACK) != 0u &&
        CCCD_FIELD_GET(cmd_sts, CSRNG_SW_CMD_STS_CMD_STS_MASK,
                       CSRNG_SW_CMD_STS_CMD_STS_POS) != CSRNG_SW_CMD_STS_CMD_STS_SUCCESS) {
      return false;
    }
    if ((CSRNG->GENBITS_VLD & CSRNG_GENBITS_VLD_GENBITS_VLD) != 0u) {
      return true;
    }
  }
  return false;
}

static bool csrng_generate_words(uint32_t words[kCsrngTotalWords]) {
  ENTROPY_SRC->CONF = CCCD_FIELD_SET(ENTROPY_SRC_CONF_RESVAL,
                                     ENTROPY_SRC_CONF_FIPS_ENABLE_MASK,
                                     ENTROPY_SRC_CONF_FIPS_ENABLE_POS,
                                     CCCD_MUBI4_TRUE);
  ENTROPY_SRC->MODULE_ENABLE = CCCD_MUBI4_TRUE;

  bool ok = false;
  if (CSRNG->REGWEN == 0u) goto cleanup;

  uint32_t ctrl = CCCD_FIELD_SET(CSRNG_CTRL_RESVAL, CSRNG_CTRL_ENABLE_MASK,
                                 CSRNG_CTRL_ENABLE_POS, CCCD_MUBI4_TRUE);
  ctrl = CCCD_FIELD_SET(ctrl, CSRNG_CTRL_SW_APP_ENABLE_MASK,
                        CSRNG_CTRL_SW_APP_ENABLE_POS, CCCD_MUBI4_TRUE);
  CSRNG->CTRL = ctrl;

  if (!csrng_submit(csrng_command(kCsrngInstantiate, 0u)) || !csrng_complete() ||
      !csrng_submit(csrng_command(kCsrngGenerate, kCsrngBlocks))) {
    goto cleanup;
  }

  for (unsigned blk = 0; blk < kCsrngBlocks; ++blk) {
    if (!csrng_wait_genbits()) goto cleanup;
    for (unsigned w = 0; w < kCsrngBlockWords; ++w) {
      words[blk * kCsrngBlockWords + w] = CSRNG->GENBITS;
    }
  }

  ok = csrng_complete() &&
       csrng_submit(csrng_command(kCsrngUninstantiate, 0u)) &&
       csrng_complete();

cleanup:
  // Restore CSRNG and entropy_src to disabled reset state so firmware can
  // cleanly re-initialize them with its own configuration (e.g. EDN/AES).
  CSRNG->CTRL = CSRNG_CTRL_RESVAL;
  ENTROPY_SRC->MODULE_ENABLE = ENTROPY_SRC_MODULE_ENABLE_RESVAL;
  ENTROPY_SRC->CONF = ENTROPY_SRC_CONF_RESVAL;
  return ok;
}

static bool write_verified_flag(void) {
  const uint32_t flag_words[2] = {kVerifiedMagic0, kVerifiedMagic1};
  return boot_flash_set_access(kBootFlashAccessProgramOnly) &&
         boot_flash_program(kVerifiedFlagOffset, (const uint8_t *)flag_words, sizeof(flag_words));
}

static bool restrict_execution(uint32_t image_bytes) {
  const uintptr_t first = (uintptr_t)CCCD_FLASH_BASE >> 2;
  const uintptr_t last = (uintptr_t)(CCCD_FLASH_BASE + image_bytes) >> 2;
  const uintptr_t flash_end = (uintptr_t)(CCCD_FLASH_BASE + CCCD_FLASH_SIZE) >> 2;
  // Locked TOR entries permit RX for the authenticated image and R for the
  // remainder of the flash. Locked entries also apply in machine mode.
  const uint32_t config = (kPmpCfgLockedTorRx << 8) | (kPmpCfgLockedTorR << 16);
  __asm__ volatile("csrw pmpaddr0, %0\n"
                   "csrw pmpaddr1, %1\n"
                   "csrw pmpaddr2, %2\n"
                   "csrw pmpcfg0, %3"
                   :: "r"(first), "r"(last), "r"(flash_end), "r"(config) : "memory");
  uint32_t actual;
  __asm__ volatile("csrr %0, pmpcfg0" : "=r"(actual));
  return actual == config;
}

bool secure_boot_verify(void) {
  const uint64_t start_cycles = read_mcycle64();
  const volatile manifest_t *const manifest =
      (const volatile manifest_t *)(uintptr_t)(CCCD_FLASH_BASE + kManifestOffset);

  const uint32_t magic = manifest->magic;
  const uint32_t format = manifest->format;
  const uint32_t size = manifest->image_bytes;
  const uint32_t entry_offset = manifest->entry_offset;
  const bool header_valid =
      magic == kManifestMagic && format == kManifestVersion &&
      entry_offset == (CCCD_FLASH_ENTRY - CCCD_FLASH_BASE) &&
      size >= entry_offset + sizeof(uint32_t) && size <= kManifestOffset &&
      (size % sizeof(uint32_t)) == 0u;

  if (!header_valid) {
    (void)boot_flash_lock_readonly();
    boot_uart1_log_timed_status("SECURE_BOOT_FAIL", read_mcycle64() - start_cycles);
    return false;
  }

  if (boot_flash_read_word(kVerifiedFlagOffset) == kVerifiedMagic0 &&
      boot_flash_read_word(kVerifiedFlagOffset + sizeof(uint32_t)) == kVerifiedMagic1) {
    const bool valid = boot_flash_lock_readonly() && restrict_execution(size);
    boot_uart1_log_timed_status(valid ? "SECURE_BOOT_FAST_OK" : "SECURE_BOOT_FAIL",
                                read_mcycle64() - start_cycles);
    return valid;
  }

  boot_progress(0u);

  uint32_t sig_r[kBootP256Words];
  uint32_t sig_s[kBootP256Words];
  for (size_t i = 0; i < kBootP256Words; ++i) {
    sig_r[i] = manifest->r[i];
    sig_s[i] = manifest->s[i];
  }

  uint32_t digest[kBootP256Words];
  uint32_t rand_words[kCsrngTotalWords];
  bool valid = hash_image((const volatile uint8_t *)manifest, size, digest) &&
               csrng_generate_words(rand_words);
  if (valid) {
    random_jitter(rand_words[8]);
    valid = boot_ecdsa_p256_verify(kBootPublicX, kBootPublicY, digest, sig_r, sig_s,
                                   rand_words, rand_words[9], boot_progress);
  }
  if (valid) {
    valid = write_verified_flag();
  }
  const bool locked = boot_flash_lock_readonly();
  if (valid && locked) {
    random_jitter(rand_words[10]);
    valid = restrict_execution(size);
  } else {
    valid = false;
  }

  scrub_words(digest, kBootP256Words);
  scrub_words(rand_words, kCsrngTotalWords);
  scrub_words(sig_r, kBootP256Words);
  scrub_words(sig_s, kBootP256Words);

  boot_uart1_log("\r\n");
  boot_uart1_log_timed_status(valid ? "SECURE_BOOT_OK" : "SECURE_BOOT_FAIL",
                              read_mcycle64() - start_cycles);
  return valid;
}
