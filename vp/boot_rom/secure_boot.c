#include "secure_boot.h"

#include <stddef.h>
#include <stdint.h>

#include "boot_ctrl.h"
#include "boot_ecdsa_p256.h"
#include "boot_flash.h"
#include "boot_hash.h"
#include "boot_key.h"
#include "boot_rng.h"
#include "boot_uart.h"
#include "boot_util.h"
#include "cccd.h"

enum {
  kManifestOffset       = CCCD_FLASH_SIZE - CCCD_FLASH_PAGE_SIZE,
  kVerifiedRecordOffset = kManifestOffset + 0x80u,

  kManifestMagic        = 0x44434343u, /* "CCCD" LE */
  kManifestVersion      = 1u,

  kVerifiedMagic0       = 0x56455249u, /* "VERI" LE */
  kVerifiedMagic1       = 0x46494544u, /* "FIED" LE */
  kVerifiedFormat       = 1u,

  /* RISC-V PMP configuration bits (locked entries also apply in M-mode). */
  kPmpCfgR              = 0x01u,
  kPmpCfgW              = 0x02u,
  kPmpCfgX              = 0x04u,
  kPmpCfgTor            = 0x08u,
  kPmpCfgNapot          = 0x18u,
  kPmpCfgLock           = 0x80u,
  kPmpCfgLockedTorRx    = kPmpCfgLock | kPmpCfgTor | kPmpCfgX | kPmpCfgR,
  kPmpCfgLockedTorR     = kPmpCfgLock | kPmpCfgTor | kPmpCfgR,
  kPmpCfgLockedNapotRw  = kPmpCfgLock | kPmpCfgNapot | kPmpCfgW | kPmpCfgR,
};

static const uint32_t kVerifiedInvMagic0 = ~((uint32_t)kVerifiedMagic0);
static const uint32_t kFlashErasedWord   = 0xFFFFFFFFu;

typedef struct {
  uint32_t magic;
  uint32_t format;
  uint32_t image_bytes;
  uint32_t entry_offset;
  uint32_t r[kBootP256Words];
  uint32_t s[kBootP256Words];
} manifest_t;

typedef struct {
  uint32_t magic0;
  uint32_t magic1;
  uint32_t format;
  uint32_t image_bytes;
  uint32_t digest[kBootSha256Words];
  uint32_t inv_magic0;
  uint32_t crc32;
} verified_record_t;

_Static_assert(__builtin_offsetof(manifest_t, r) == 16u && sizeof(manifest_t) == 80u,
               "Manifest layout must match sign_fw.py");
_Static_assert(__builtin_offsetof(verified_record_t, crc32) == 52u &&
                   sizeof(verified_record_t) == 56u,
               "Verified record layout must match docs/BOOT_FLOW_SPEC.md");
_Static_assert(kVerifiedRecordOffset >= kManifestOffset + sizeof(manifest_t),
               "Verified record must not overlap manifest");
_Static_assert((kVerifiedRecordOffset % FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES) == 0u,
               "Verified record must align to flash program window");
_Static_assert(kVerifiedRecordOffset + sizeof(verified_record_t) <= CCCD_FLASH_SIZE,
               "Verified record must fit inside flash");
_Static_assert((CCCD_SRAM_SIZE & (CCCD_SRAM_SIZE - 1u)) == 0u &&
                   (CCCD_SRAM_BASE % CCCD_SRAM_SIZE) == 0u,
               "SRAM region must be naturally aligned power-of-2 for PMP NAPOT");

static void boot_progress(unsigned pct) {
  boot_uart1_log_progress("Verifying", pct);
}

static hardened_bool_t validate_manifest_header(const volatile manifest_t *manifest,
                                                uint32_t *image_bytes_out) {
  const uint32_t magic = manifest->magic;
  const uint32_t format = manifest->format;
  const uint32_t size = manifest->image_bytes;
  const uint32_t entry_offset = manifest->entry_offset;

  const bool ok =
      magic == kManifestMagic &&
      format == kManifestVersion &&
      entry_offset == (CCCD_FLASH_ENTRY - CCCD_FLASH_BASE) &&
      size >= entry_offset + sizeof(uint32_t) &&
      size <= kManifestOffset &&
      (size % sizeof(uint32_t)) == 0u;

  if (!ok) {
    return kHardenedBoolFalse;
  }
  *image_bytes_out = size;
  return kHardenedBoolTrue;
}

static void read_verified_record(verified_record_t *record) {
  uint32_t *const words = (uint32_t *)record;
  const size_t count = sizeof(*record) / sizeof(uint32_t);
  for (size_t i = 0; i < count; ++i) {
    words[i] = boot_flash_read_word(kVerifiedRecordOffset + (uint32_t)(i * sizeof(uint32_t)));
  }
}

static bool verified_record_is_blank(const verified_record_t *record) {
  const uint32_t *const words = (const uint32_t *)record;
  const size_t count = sizeof(*record) / sizeof(uint32_t);
  for (size_t i = 0; i < count; ++i) {
    if (words[i] != kFlashErasedWord) {
      return false;
    }
  }
  return true;
}

static hardened_bool_t verified_record_is_valid(const verified_record_t *record,
                                                uint32_t expected_image_bytes) {
  const uint32_t crc = boot_crc32((const uint8_t *)record,
                                  __builtin_offsetof(verified_record_t, crc32));
  const bool ok =
      record->magic0 == kVerifiedMagic0 &&
      record->magic1 == kVerifiedMagic1 &&
      record->inv_magic0 == kVerifiedInvMagic0 &&
      record->format == kVerifiedFormat &&
      record->image_bytes == expected_image_bytes &&
      record->crc32 == crc;
  return ok ? kHardenedBoolTrue : kHardenedBoolFalse;
}

static bool write_verified_record(uint32_t image_bytes,
                                  const uint32_t digest[kBootSha256Words]) {
  verified_record_t record;
  record.magic0 = kVerifiedMagic0;
  record.magic1 = kVerifiedMagic1;
  record.format = kVerifiedFormat;
  record.image_bytes = image_bytes;
  for (size_t i = 0; i < kBootSha256Words; ++i) {
    record.digest[i] = digest[i];
  }
  record.inv_magic0 = kVerifiedInvMagic0;
  record.crc32 = boot_crc32((const uint8_t *)&record,
                            __builtin_offsetof(verified_record_t, crc32));

  const bool written =
      boot_flash_set_access(kBootFlashAccessProgramOnly) &&
      boot_flash_program(kVerifiedRecordOffset, (const uint8_t *)&record, sizeof(record));

  verified_record_t readback;
  read_verified_record(&readback);
  const hardened_bool_t match = boot_consttime_equal_u32(
      (const uint32_t *)&record, (const uint32_t *)&readback,
      sizeof(record) / sizeof(uint32_t));

  boot_scrub_words((uint32_t *)&record, sizeof(record) / sizeof(uint32_t));
  boot_scrub_words((uint32_t *)&readback, sizeof(readback) / sizeof(uint32_t));
  return written && hardened_is_true(match);
}

static hardened_bool_t restrict_execution(uint32_t image_bytes) {
  const uintptr_t flash_first = (uintptr_t)CCCD_FLASH_BASE >> 2;
  const uintptr_t flash_code_end = (uintptr_t)(CCCD_FLASH_BASE + image_bytes) >> 2;
  const uintptr_t flash_end = (uintptr_t)(CCCD_FLASH_BASE + CCCD_FLASH_SIZE) >> 2;
  const uintptr_t sram_napot =
      ((uintptr_t)CCCD_SRAM_BASE >> 2) | (((uintptr_t)CCCD_SRAM_SIZE >> 3) - 1u);

  // Locked entries also enforce permissions in M-mode:
  //   entry 1 (TOR):   [FLASH_BASE, FLASH_BASE + image_bytes) -> R+X
  //   entry 2 (TOR):   [FLASH_BASE + image_bytes, FLASH_END)  -> R
  //   entry 3 (NAPOT): [SRAM_BASE, SRAM_BASE + SRAM_SIZE)     -> R+W (no execute)
  const uint32_t config = (kPmpCfgLockedTorRx << 8) |
                          (kPmpCfgLockedTorR << 16) |
                          (kPmpCfgLockedNapotRw << 24);

  __asm__ volatile(
      "csrw pmpaddr0, %0\n"
      "csrw pmpaddr1, %1\n"
      "csrw pmpaddr2, %2\n"
      "csrw pmpaddr3, %3\n"
      "csrw pmpcfg0, %4"
      :: "r"(flash_first), "r"(flash_code_end), "r"(flash_end),
         "r"(sram_napot), "r"(config)
      : "memory");

  uint32_t actual_cfg = 0u;
  uint32_t actual_a1 = 0u;
  uint32_t actual_a2 = 0u;
  uint32_t actual_a3 = 0u;
  __asm__ volatile(
      "csrr %0, pmpcfg0\n"
      "csrr %1, pmpaddr1\n"
      "csrr %2, pmpaddr2\n"
      "csrr %3, pmpaddr3"
      : "=r"(actual_cfg), "=r"(actual_a1), "=r"(actual_a2), "=r"(actual_a3));

  const bool match = actual_cfg == config &&
                     actual_a1 == flash_code_end &&
                     actual_a2 == flash_end &&
                     actual_a3 == sram_napot;
  return match ? kHardenedBoolTrue : kHardenedBoolFalse;
}

static hardened_bool_t verify_fast_boot(const volatile manifest_t *manifest,
                                        uint32_t image_bytes,
                                        const verified_record_t *record) {
  boot_ctrl_set_stage(kBootStageFastBoot);

  uint32_t digest[kBootSha256Words];
  hardened_bool_t result = kHardenedBoolFalse;

  if (boot_hash_sha256_image((const volatile uint8_t *)manifest,
                             __builtin_offsetof(manifest_t, r), image_bytes, digest)) {
    const hardened_bool_t cmp1 = boot_consttime_equal_u32(digest, record->digest, kBootSha256Words);
    boot_random_jitter(digest[0]);
    const hardened_bool_t cmp2 = boot_consttime_equal_u32(digest, record->digest, kBootSha256Words);
    if (hardened_is_true(cmp1) && hardened_is_true(cmp2)) {
      result = kHardenedBoolTrue;
    }
  }

  boot_scrub_words(digest, kBootSha256Words);
  return result;
}

static hardened_bool_t verify_cold_boot(const volatile manifest_t *manifest,
                                        uint32_t image_bytes,
                                        uint32_t *jitter_seed_out) {
  boot_ctrl_set_stage(kBootStageColdBoot);
  boot_progress(0u);

  uint32_t sig_r[kBootP256Words];
  uint32_t sig_s[kBootP256Words];
  uint32_t digest[kBootSha256Words];
  uint32_t rand_words[kBootRngTotalWords];

  for (size_t i = 0; i < kBootP256Words; ++i) {
    sig_r[i] = manifest->r[i];
    sig_s[i] = manifest->s[i];
  }

  hardened_bool_t result = kHardenedBoolFalse;
  const bool inputs_ok =
      boot_hash_sha256_image((const volatile uint8_t *)manifest,
                             __builtin_offsetof(manifest_t, r), image_bytes, digest) &&
      boot_rng_generate_words(rand_words);

  if (inputs_ok) {
    *jitter_seed_out = rand_words[10];
    boot_random_jitter(rand_words[8]);
    const bool ecdsa_ok = boot_ecdsa_p256_verify(
        kBootPublicX, kBootPublicY, digest, sig_r, sig_s,
        rand_words, rand_words[9], boot_progress);
    boot_random_jitter(rand_words[11]);
    if (ecdsa_ok && write_verified_record(image_bytes, digest)) {
      result = kHardenedBoolTrue;
    }
  }

  boot_scrub_words(digest, kBootSha256Words);
  boot_scrub_words(rand_words, kBootRngTotalWords);
  boot_scrub_words(sig_r, kBootP256Words);
  boot_scrub_words(sig_s, kBootP256Words);
  boot_uart1_log("\r\n");
  return result;
}

hardened_bool_t secure_boot_verify(void) {
  const uint64_t start_cycles = boot_read_mcycle64();
  const volatile manifest_t *const manifest =
      (const volatile manifest_t *)(uintptr_t)(CCCD_FLASH_BASE + kManifestOffset);

  boot_ctrl_set_stage(kBootStageVerify);

  uint32_t image_bytes = 0u;
  if (!hardened_is_true(validate_manifest_header(manifest, &image_bytes))) {
    (void)boot_flash_lock_readonly();
    boot_uart1_log_timed_status("SECURE_BOOT_FAIL", boot_read_mcycle64() - start_cycles);
    return kHardenedBoolFalse;
  }

  verified_record_t record;
  read_verified_record(&record);

  uint32_t jitter_seed = record.crc32;
  const char *ok_banner = "SECURE_BOOT_OK";
  hardened_bool_t verified = kHardenedBoolFalse;

  if (hardened_is_true(verified_record_is_valid(&record, image_bytes))) {
    ok_banner = "SECURE_BOOT_FAST_OK";
    verified = verify_fast_boot(manifest, image_bytes, &record);
  } else if (verified_record_is_blank(&record)) {
    verified = verify_cold_boot(manifest, image_bytes, &jitter_seed);
  } else {
    // Non-blank, corrupted Verified Record: fail closed instead of silently recovering.
    verified = kHardenedBoolFalse;
  }

  boot_scrub_words((uint32_t *)&record, sizeof(record) / sizeof(uint32_t));
  boot_hash_clear();
  boot_rng_clear();

  const bool flash_locked = boot_flash_lock_readonly();
  hardened_bool_t final_ok = kHardenedBoolFalse;

  if (hardened_is_true(verified) && flash_locked) {
    boot_random_jitter(jitter_seed);
    const hardened_bool_t pmp_ok = restrict_execution(image_bytes);
    if (hardened_is_true(verified) && hardened_is_true(pmp_ok)) {
      boot_ctrl_set_stage(kBootStageLocked);
      final_ok = kHardenedBoolTrue;
    }
  }

  boot_uart1_log_timed_status(hardened_is_true(final_ok) ? ok_banner : "SECURE_BOOT_FAIL",
                              boot_read_mcycle64() - start_cycles);
  return final_ok;
}
