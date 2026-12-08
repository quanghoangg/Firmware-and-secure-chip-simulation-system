#include "secure_boot.h"

#include "boot_key.h"
#include "cccd.h"
#include "example/otbn/p256_vector.h"
#include "hw/top/csrng_regs.h"
#include "hw/top/edn_regs.h"
#include "hw/top/entropy_src_regs.h"
#include "hw/top/flash_ctrl_regs.h"
#include "hw/top/hmac_regs.h"
#include "hw/top/otbn_regs.h"
#include "hw/top/uart_regs.h"
#include "sw/device/lib/base/multibits.h"

#define REG32(base, offset) (*(volatile uint32_t *)((base) + (offset)))
#define BIT32(bit) (UINT32_C(1) << (bit))
#define FIELD(value, shift, mask, data) \
  (((value) & ~((uint32_t)(mask) << (shift))) | ((uint32_t)(data) << (shift)))

enum {
  kScalarWords = 8,
  kManifestOffset = CCCD_FLASH_SIZE - CCCD_FLASH_PAGE_SIZE,
  kManifestMagic = 0x44434343,  // "CCCD" as a little-endian word.
  kManifestVersion = 1,
  kOtbnExecute = 0xd8,
  kOtbnIdle = 0,
  kOtbnLocked = 0xff,
  kOtbnResultOk = 0x739,
  kPollLimit = 200000,
};

typedef struct {
  uint32_t magic;
  uint32_t format;
  uint32_t image_bytes;
  uint32_t entry_offset;
  uint32_t r[kScalarWords];
  uint32_t s[kScalarWords];
} manifest_t;

_Static_assert(__builtin_offsetof(manifest_t, r) == 16 && sizeof(manifest_t) == 80,
               "Manifest layout must match sign_fw.py");
_Static_assert(CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE <= FLASH_CTRL_MP_REGION_0_SIZE_0_MASK,
               "Flash region zero must cover the entire flash");

static bool wait_bits(volatile const uint32_t *reg, uint32_t mask, uint32_t value,
                      uint32_t errors) {
  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t state = *reg;
    if ((state & errors) != 0) {
      return false;
    }
    if ((state & mask) == value) {
      return true;
    }
  }
  return false;
}

static void boot_log(const char *message) {
  const uint32_t nco = ((uint64_t)CCCD_UART_BAUD << 20) / CCCD_CLOCK_HZ;
  REG32(CCCD_UART0_BASE, UART_CTRL_REG_OFFSET) =
      (nco << UART_CTRL_NCO_OFFSET) | BIT32(UART_CTRL_TX_BIT);
  while (*message != '\0') {
    if (!wait_bits(&REG32(CCCD_UART0_BASE, UART_STATUS_REG_OFFSET),
                   BIT32(UART_STATUS_TXFULL_BIT), 0, 0)) {
      return;
    }
    REG32(CCCD_UART0_BASE, UART_WDATA_REG_OFFSET) = (uint8_t)*message++;
  }
  const uint32_t idle = BIT32(UART_STATUS_TXIDLE_BIT);
  wait_bits(&REG32(CCCD_UART0_BASE, UART_STATUS_REG_OFFSET), idle, idle, 0);
}

static bool lock_flash(void) {
  // The first region has priority. Leave program/erase disabled and lock it
  // over all pages, including the manifest. Bank erase has a separate lock.
  const uint32_t bounds =
      (CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE) << FLASH_CTRL_MP_REGION_0_SIZE_0_OFFSET;
  const uint32_t config = (FLASH_CTRL_MP_REGION_CFG_0_REG_RESVAL &
      ~((FLASH_CTRL_MP_REGION_CFG_0_EN_0_MASK << FLASH_CTRL_MP_REGION_CFG_0_EN_0_OFFSET) |
        (FLASH_CTRL_MP_REGION_CFG_0_RD_EN_0_MASK << FLASH_CTRL_MP_REGION_CFG_0_RD_EN_0_OFFSET))) |
      (kMultiBitBool4True << FLASH_CTRL_MP_REGION_CFG_0_EN_0_OFFSET) |
      (kMultiBitBool4True << FLASH_CTRL_MP_REGION_CFG_0_RD_EN_0_OFFSET);
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_REGION_0_REG_OFFSET) = bounds;
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_REGION_CFG_0_REG_OFFSET) = config;
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_REGION_CFG_REGWEN_0_REG_OFFSET) = 0;
  REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_BANK_CFG_REGWEN_REG_OFFSET) = 0;
  return REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_REGION_0_REG_OFFSET) == bounds &&
         REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_REGION_CFG_0_REG_OFFSET) == config &&
         REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_REGION_CFG_REGWEN_0_REG_OFFSET) == 0 &&
         REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_BANK_CFG_REGWEN_REG_OFFSET) == 0 &&
         REG32(CCCD_FLASH_CTRL_BASE, FLASH_CTRL_MP_BANK_CFG_SHADOWED_REG_OFFSET) == 0;
}

static bool hash_image(const volatile uint8_t *header, uint32_t size, uint32_t digest[8]) {
  const uint32_t idle = BIT32(HMAC_STATUS_HMAC_IDLE_BIT);
  if (!wait_bits(&REG32(CCCD_HMAC_BASE, HMAC_STATUS_REG_OFFSET), idle, idle, 0)) {
    return false;
  }
  const uint32_t done = BIT32(HMAC_INTR_STATE_HMAC_DONE_BIT);
  const uint32_t error = BIT32(HMAC_INTR_STATE_HMAC_ERR_BIT);
  REG32(CCCD_HMAC_BASE, HMAC_INTR_STATE_REG_OFFSET) = done | error;
  REG32(CCCD_HMAC_BASE, HMAC_CFG_REG_OFFSET) =
      FIELD(HMAC_CFG_REG_RESVAL, HMAC_CFG_DIGEST_SIZE_OFFSET, HMAC_CFG_DIGEST_SIZE_MASK,
            HMAC_CFG_DIGEST_SIZE_VALUE_SHA2_256) | BIT32(HMAC_CFG_SHA_EN_BIT);
  REG32(CCCD_HMAC_BASE, HMAC_CMD_REG_OFFSET) = BIT32(HMAC_CMD_HASH_START_BIT);
  volatile uint8_t *const fifo = (volatile uint8_t *)(CCCD_HMAC_BASE + HMAC_MSG_FIFO_REG_OFFSET);
  const volatile uint8_t *const firmware = (const volatile uint8_t *)CCCD_FLASH_BASE;
  for (uint32_t i = 0; i < size; ++i) {
    *fifo = firmware[i];
  }
  for (unsigned i = 0; i < __builtin_offsetof(manifest_t, r); ++i) {
    *fifo = header[i];
  }
  REG32(CCCD_HMAC_BASE, HMAC_CMD_REG_OFFSET) = BIT32(HMAC_CMD_HASH_PROCESS_BIT);
  if (!wait_bits(&REG32(CCCD_HMAC_BASE, HMAC_INTR_STATE_REG_OFFSET), done, done, error)) {
    return false;
  }
  // SHA outputs most-significant word first. OTBN stores scalars low word first.
  for (unsigned i = 0; i < kScalarWords; ++i) {
    digest[i] = REG32(CCCD_HMAC_BASE, HMAC_DIGEST_0_REG_OFFSET + 4 * (kScalarWords - 1 - i));
  }
  REG32(CCCD_HMAC_BASE, HMAC_INTR_STATE_REG_OFFSET) = done;
  REG32(CCCD_HMAC_BASE, HMAC_CFG_REG_OFFSET) = HMAC_CFG_REG_RESVAL;
  return true;
}

static bool start_entropy(void) {
  REG32(CCCD_ENTROPY_SRC_BASE, ENTROPY_SRC_CONF_REG_OFFSET) =
      FIELD(ENTROPY_SRC_CONF_REG_RESVAL, ENTROPY_SRC_CONF_FIPS_ENABLE_OFFSET,
            ENTROPY_SRC_CONF_FIPS_ENABLE_MASK, kMultiBitBool4True);
  REG32(CCCD_ENTROPY_SRC_BASE, ENTROPY_SRC_MODULE_ENABLE_REG_OFFSET) = kMultiBitBool4True;
  REG32(CCCD_CSRNG_BASE, CSRNG_CTRL_REG_OFFSET) =
      FIELD(CSRNG_CTRL_REG_RESVAL, CSRNG_CTRL_ENABLE_OFFSET, CSRNG_CTRL_ENABLE_MASK,
            kMultiBitBool4True);

  const uint32_t use_entropy_source = kMultiBitBool4False << 8;
  REG32(CCCD_EDN_BASE, EDN_RESEED_CMD_REG_OFFSET) = use_entropy_source | 2u;
  REG32(CCCD_EDN_BASE, EDN_GENERATE_CMD_REG_OFFSET) = (4u << 12) | use_entropy_source | 3u;
  REG32(CCCD_EDN_BASE, EDN_MAX_NUM_REQS_BETWEEN_RESEEDS_REG_OFFSET) = 4;
  uint32_t control = FIELD(EDN_CTRL_REG_RESVAL, EDN_CTRL_EDN_ENABLE_OFFSET,
                           EDN_CTRL_EDN_ENABLE_MASK, kMultiBitBool4True);
  REG32(CCCD_EDN_BASE, EDN_CTRL_REG_OFFSET) =
      FIELD(control, EDN_CTRL_AUTO_REQ_MODE_OFFSET, EDN_CTRL_AUTO_REQ_MODE_MASK,
            kMultiBitBool4True);
  const uint32_t ready = BIT32(EDN_SW_CMD_STS_CMD_RDY_BIT) | BIT32(EDN_SW_CMD_STS_CMD_REG_RDY_BIT);
  volatile const uint32_t *const status = &REG32(CCCD_EDN_BASE, EDN_SW_CMD_STS_REG_OFFSET);
  if (!wait_bits(status, ready, ready, 0)) {
    return false;
  }
  REG32(CCCD_EDN_BASE, EDN_SW_CMD_REQ_REG_OFFSET) = use_entropy_source | 1u;
  const uint32_t ack = BIT32(EDN_SW_CMD_STS_CMD_ACK_BIT);
  return wait_bits(status, ack, ack, EDN_SW_CMD_STS_CMD_STS_MASK << EDN_SW_CMD_STS_CMD_STS_OFFSET);
}

static bool otbn_idle(void) {
  for (unsigned i = 0; i < kPollLimit; ++i) {
    const uint32_t status = REG32(CCCD_OTBN_BASE, OTBN_STATUS_REG_OFFSET);
    if (status == kOtbnIdle || status == kOtbnLocked) {
      return status == kOtbnIdle;
    }
  }
  return false;
}

static void write_scalar(unsigned offset, const volatile uint32_t words[kScalarWords]) {
  for (unsigned i = 0; i < kScalarWords; ++i) {
    REG32(CCCD_OTBN_BASE, OTBN_DMEM_REG_OFFSET + offset + 4 * i) = words[i];
  }
}

static bool verify_signature(const volatile manifest_t *manifest, const uint32_t digest[8]) {
  if (!start_entropy() || !otbn_idle()) {
    return false;
  }
  for (unsigned i = 0; i < sizeof(kP256Imem) / sizeof(kP256Imem[0]); ++i) {
    REG32(CCCD_OTBN_BASE, OTBN_IMEM_REG_OFFSET + 4 * i) = kP256Imem[i];
  }
  for (unsigned i = 0; i < sizeof(kP256Dmem) / sizeof(kP256Dmem[0]); ++i) {
    REG32(CCCD_OTBN_BASE, OTBN_DMEM_REG_OFFSET + 4 * i) = kP256Dmem[i];
  }
  write_scalar(kP256DigestOffset, digest);
  write_scalar(kP256SignatureROffset, manifest->r);
  write_scalar(kP256SignatureSOffset, manifest->s);
  write_scalar(kP256PublicXOffset, kBootPublicX);
  write_scalar(kP256PublicYOffset, kBootPublicY);

  const uint32_t done = BIT32(OTBN_INTR_STATE_DONE_BIT);
  REG32(CCCD_OTBN_BASE, OTBN_INTR_STATE_REG_OFFSET) = done;
  REG32(CCCD_OTBN_BASE, OTBN_CMD_REG_OFFSET) = kOtbnExecute;
  if (!wait_bits(&REG32(CCCD_OTBN_BASE, OTBN_INTR_STATE_REG_OFFSET), done, done, 0) ||
      !otbn_idle() || REG32(CCCD_OTBN_BASE, OTBN_ERR_BITS_REG_OFFSET) != 0 ||
      REG32(CCCD_OTBN_BASE, OTBN_DMEM_REG_OFFSET + kP256StatusOffset) != kOtbnResultOk) {
    return false;
  }
  uint32_t difference = 0;
  for (unsigned i = 0; i < kScalarWords; ++i) {
    difference |= REG32(CCCD_OTBN_BASE, OTBN_DMEM_REG_OFFSET + kP256RecoveredROffset + 4 * i) ^
                  manifest->r[i];
  }
  return difference == 0;
}

static bool restrict_execution(uint32_t image_bytes) {
  const uintptr_t first = CCCD_FLASH_BASE >> 2;
  const uintptr_t last = (CCCD_FLASH_BASE + image_bytes) >> 2;
  const uintptr_t flash_end = (CCCD_FLASH_BASE + CCCD_FLASH_SIZE) >> 2;
  // Locked TOR entries permit RX for the authenticated image and R for the
  // remainder of the flash. Locked entries also apply in machine mode.
  const uint32_t config = (0x8du << 8) | (0x89u << 16);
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
  const volatile manifest_t *manifest = (const volatile manifest_t *)(CCCD_FLASH_BASE + kManifestOffset);
  uint32_t digest[kScalarWords];
  bool valid = lock_flash();
  if (valid) {
    const uint32_t size = manifest->image_bytes;
    valid = manifest->magic == kManifestMagic && manifest->format == kManifestVersion &&
            manifest->entry_offset == CCCD_FLASH_ENTRY - CCCD_FLASH_BASE &&
            size >= manifest->entry_offset + sizeof(uint32_t) && size <= kManifestOffset &&
            size % sizeof(uint32_t) == 0 &&
            hash_image((const volatile uint8_t *)manifest, size, digest) &&
            verify_signature(manifest, digest) && restrict_execution(size);
  }
  boot_log(valid ? "SECURE_BOOT_OK\r\n" : "SECURE_BOOT_FAIL\r\n");
  return valid;
}
