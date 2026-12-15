#include "secure_boot.h"

#include <stddef.h>

#include "boot_key.h"
#include "cccd.h"
#include "hw/top/csrng_regs.h"
#include "hw/top/entropy_src_regs.h"
#include "hw/top/flash_ctrl_regs.h"
#include "hw/top/hmac_regs.h"
#include "hw/top/uart_regs.h"
#include "sw/device/lib/base/multibits.h"

#define REG32(base, offset) (*(volatile uint32_t *)((base) + (offset)))
#define BIT32(bit) (UINT32_C(1) << (bit))
#define FIELD(value, shift, mask, data) \
  (((value) & ~((uint32_t)(mask) << (shift))) | ((uint32_t)(data) << (shift)))

enum {
  kScalarWords = 8,
  kCsrngBlockWords = 4,
  kCsrngInstantiate = 1,
  kCsrngGenerate = 3,
  kCsrngUninstantiate = 5,
  kManifestOffset = CCCD_FLASH_SIZE - CCCD_FLASH_PAGE_SIZE,
  kManifestMagic = 0x44434343,  // "CCCD" as a little-endian word.
  kManifestVersion = 1,
  kPollLimit = 200000,

  // 32-bit CIOS 256-bit Montgomery multiplier registers (0x200..0x29F).
  kMulCtrl = 0x200,
  kMulStatus = 0x204,
  kMulN0Prime = 0x208,
  kMulABase = 0x220,
  kMulBBase = 0x240,
  kMulNBase = 0x260,
  kMulResBase = 0x280,
  kMulStartBit = 1u << 0,
  kMulReadyBit = 1u << 0,
  kMulPollLimit = 10000u,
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

// NIST P-256 domain parameters in little-endian 32-bit word order (word 0 = LSW).
static const uint32_t kP256P[8] = {
    0xffffffffu, 0xffffffffu, 0xffffffffu, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000001u, 0xffffffffu,
};
static const uint32_t kP256RModP[8] = {
    0x00000001u, 0x00000000u, 0x00000000u, 0xffffffffu,
    0xffffffffu, 0xffffffffu, 0xfffffffeu, 0x00000000u,
};
static const uint32_t kP256R2ModP[8] = {
    0x00000003u, 0x00000000u, 0xffffffffu, 0xfffffffbu,
    0xfffffffeu, 0xffffffffu, 0xfffffffdu, 0x00000004u,
};
static const uint32_t kP256N[8] = {
    0xfc632551u, 0xf3b9cac2u, 0xa7179e84u, 0xbce6faadu,
    0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu,
};
static const uint32_t kP256NMinus2[8] = {
    0xfc63254fu, 0xf3b9cac2u, 0xa7179e84u, 0xbce6faadu,
    0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu,
};
static const uint32_t kP256RModN[8] = {
    0x039cdaafu, 0x0c46353du, 0x58e8617bu, 0x43190552u,
    0x00000000u, 0x00000000u, 0xffffffffu, 0x00000000u,
};
static const uint32_t kP256R2ModN[8] = {
    0xbe79eea2u, 0x83244c95u, 0x49bd6fa6u, 0x4699799cu,
    0x2b6bec59u, 0x2845b239u, 0xf3d95620u, 0x66e12d94u,
};
static const uint32_t kP256B[8] = {
    0x27d2604bu, 0x3bce3c3eu, 0xcc53b0f6u, 0x651d06b0u,
    0x769886bcu, 0xb3ebbd55u, 0xaa3a93e7u, 0x5ac635d8u,
};
static const uint32_t kP256Gx[8] = {
    0xd898c296u, 0xf4a13945u, 0x2deb33a0u, 0x77037d81u,
    0x63a440f2u, 0xf8bce6e5u, 0xe12c4247u, 0x6b17d1f2u,
};
static const uint32_t kP256Gy[8] = {
    0x37bf51f5u, 0xcbb64068u, 0x6b315eceu, 0x2bce3357u,
    0x7c0f9e16u, 0x8ee7eb4au, 0xfe1a7f9bu, 0x4fe342e2u,
};
static const uint32_t kOne[8] = {1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};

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

static void random_jitter(uint32_t seed) {
  uint32_t delay = seed & 0xffu;
  while (delay-- != 0u) {
    __asm__ volatile("nop");
  }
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
  // SHA outputs most-significant word first; ECDSA/Montgomery uses low word first.
  for (unsigned i = 0; i < kScalarWords; ++i) {
    digest[i] = REG32(CCCD_HMAC_BASE, HMAC_DIGEST_0_REG_OFFSET + 4 * (kScalarWords - 1 - i));
  }
  REG32(CCCD_HMAC_BASE, HMAC_INTR_STATE_REG_OFFSET) = done;
  REG32(CCCD_HMAC_BASE, HMAC_CFG_REG_OFFSET) = HMAC_CFG_REG_RESVAL;
  return true;
}

static uint32_t csrng_command(uint32_t op, uint32_t generate_blocks) {
  return (generate_blocks << 12) | ((uint32_t)kMultiBitBool4False << 8) | op;
}

static bool csrng_submit(uint32_t command) {
  const uint32_t ready = BIT32(CSRNG_SW_CMD_STS_CMD_RDY_BIT);
  if (!wait_bits(&REG32(CCCD_CSRNG_BASE, CSRNG_SW_CMD_STS_REG_OFFSET), ready, ready, 0)) {
    return false;
  }
  REG32(CCCD_CSRNG_BASE, CSRNG_CMD_REQ_REG_OFFSET) = command;
  return true;
}

static bool csrng_complete(void) {
  const uint32_t ack = BIT32(CSRNG_SW_CMD_STS_CMD_ACK_BIT);
  const uint32_t error = CSRNG_SW_CMD_STS_CMD_STS_MASK << CSRNG_SW_CMD_STS_CMD_STS_OFFSET;
  return wait_bits(&REG32(CCCD_CSRNG_BASE, CSRNG_SW_CMD_STS_REG_OFFSET), ack, ack, error);
}

static bool csrng_generate_words(uint32_t words[12]) {
  REG32(CCCD_ENTROPY_SRC_BASE, ENTROPY_SRC_CONF_REG_OFFSET) =
      FIELD(ENTROPY_SRC_CONF_REG_RESVAL, ENTROPY_SRC_CONF_FIPS_ENABLE_OFFSET,
            ENTROPY_SRC_CONF_FIPS_ENABLE_MASK, kMultiBitBool4True);
  REG32(CCCD_ENTROPY_SRC_BASE, ENTROPY_SRC_MODULE_ENABLE_REG_OFFSET) = kMultiBitBool4True;

  if (REG32(CCCD_CSRNG_BASE, CSRNG_REGWEN_REG_OFFSET) == 0) {
    return false;
  }
  uint32_t ctrl = FIELD(CSRNG_CTRL_REG_RESVAL, CSRNG_CTRL_ENABLE_OFFSET,
                        CSRNG_CTRL_ENABLE_MASK, kMultiBitBool4True);
  ctrl = FIELD(ctrl, CSRNG_CTRL_SW_APP_ENABLE_OFFSET,
               CSRNG_CTRL_SW_APP_ENABLE_MASK, kMultiBitBool4True);
  REG32(CCCD_CSRNG_BASE, CSRNG_CTRL_REG_OFFSET) = ctrl;

  if (!csrng_submit(csrng_command(kCsrngInstantiate, 0)) || !csrng_complete()) {
    return false;
  }

  const uint32_t blocks = 3;  // 3 * 4 = 12 words (8 for Jacobian lambda + jitter seeds).
  if (!csrng_submit(csrng_command(kCsrngGenerate, blocks))) {
    return false;
  }

  for (unsigned blk = 0; blk < blocks; ++blk) {
    bool ready = false;
    for (unsigned i = 0; i < kPollLimit; ++i) {
      const uint32_t cmd_sts = REG32(CCCD_CSRNG_BASE, CSRNG_SW_CMD_STS_REG_OFFSET);
      if ((cmd_sts & BIT32(CSRNG_SW_CMD_STS_CMD_ACK_BIT)) != 0 &&
          ((cmd_sts >> CSRNG_SW_CMD_STS_CMD_STS_OFFSET) & CSRNG_SW_CMD_STS_CMD_STS_MASK) !=
              CSRNG_SW_CMD_STS_CMD_STS_VALUE_SUCCESS) {
        return false;
      }
      if ((REG32(CCCD_CSRNG_BASE, CSRNG_GENBITS_VLD_REG_OFFSET) &
           BIT32(CSRNG_GENBITS_VLD_GENBITS_VLD_BIT)) != 0) {
        ready = true;
        break;
      }
    }
    if (!ready) {
      return false;
    }
    for (unsigned w = 0; w < kCsrngBlockWords; ++w) {
      words[blk * kCsrngBlockWords + w] = REG32(CCCD_CSRNG_BASE, CSRNG_GENBITS_REG_OFFSET);
    }
  }

  if (!csrng_complete()) {
    return false;
  }
  const bool ok = csrng_submit(csrng_command(kCsrngUninstantiate, 0)) && csrng_complete();
  // Return CSRNG and entropy_src to disabled reset state so firmware can
  // cleanly re-initialize them with its own configuration (e.g. EDN/AES).
  REG32(CCCD_CSRNG_BASE, CSRNG_CTRL_REG_OFFSET) = CSRNG_CTRL_REG_RESVAL;
  REG32(CCCD_ENTROPY_SRC_BASE, ENTROPY_SRC_MODULE_ENABLE_REG_OFFSET) =
      ENTROPY_SRC_MODULE_ENABLE_REG_RESVAL;
  REG32(CCCD_ENTROPY_SRC_BASE, ENTROPY_SRC_CONF_REG_OFFSET) = ENTROPY_SRC_CONF_REG_RESVAL;
  return ok;
}

static void u256_copy(uint32_t dst[8], const uint32_t src[8]) {
  for (size_t i = 0; i < 8; ++i) {
    dst[i] = src[i];
  }
}

static bool u256_is_zero(const uint32_t a[8]) {
  uint32_t acc = 0;
  for (size_t i = 0; i < 8; ++i) {
    acc |= a[i];
  }
  return acc == 0;
}

static bool u256_equal(const uint32_t a[8], const uint32_t b[8]) {
  uint32_t diff = 0;
  for (size_t i = 0; i < 8; ++i) {
    diff |= a[i] ^ b[i];
  }
  return diff == 0;
}

static bool u256_gte(const uint32_t a[8], const uint32_t b[8]) {
  for (size_t i = 8; i > 0; --i) {
    if (a[i - 1] != b[i - 1]) {
      return a[i - 1] > b[i - 1];
    }
  }
  return true;
}

static void mod_add(uint32_t out[8], const uint32_t a[8], const uint32_t b[8],
                    const uint32_t mod[8]) {
  uint32_t carry = 0;
  for (size_t i = 0; i < 8; ++i) {
    const uint32_t ai = a[i];
    const uint32_t s1 = ai + b[i];
    const uint32_t s2 = s1 + carry;
    carry = (s1 < ai) + (s2 < s1);
    out[i] = s2;
  }
  if (carry != 0 || u256_gte(out, mod)) {
    uint32_t borrow = 0;
    for (size_t i = 0; i < 8; ++i) {
      const uint32_t oi = out[i];
      const uint32_t d1 = oi - mod[i];
      const uint32_t d2 = d1 - borrow;
      borrow = (oi < mod[i]) + (d1 < borrow);
      out[i] = d2;
    }
  }
}

static void mod_sub(uint32_t out[8], const uint32_t a[8], const uint32_t b[8],
                    const uint32_t mod[8]) {
  uint32_t borrow = 0;
  for (size_t i = 0; i < 8; ++i) {
    const uint32_t ai = a[i];
    const uint32_t d1 = ai - b[i];
    const uint32_t d2 = d1 - borrow;
    borrow = (ai < b[i]) + (d1 < borrow);
    out[i] = d2;
  }
  if (borrow != 0) {
    uint32_t carry = 0;
    for (size_t i = 0; i < 8; ++i) {
      const uint32_t oi = out[i];
      const uint32_t s1 = oi + mod[i];
      const uint32_t s2 = s1 + carry;
      carry = (s1 < oi) + (s2 < s1);
      out[i] = s2;
    }
  }
}

static uint32_t compute_n0_prime(uint32_t n0) {
  uint32_t inv = 1u;
  for (unsigned i = 0; i < 5u; ++i) {
    inv *= 2u - n0 * inv;
  }
  return 0u - inv;
}

static bool mont_wait_ready(void) {
  for (uint32_t i = 0; i < kMulPollLimit; ++i) {
    if ((REG32(CCCD_MONT_BASE, kMulStatus) & kMulReadyBit) != 0) {
      return true;
    }
  }
  return false;
}

static bool mont_set_modulus(const uint32_t mod[8]) {
  if (!mont_wait_ready()) {
    return false;
  }
  REG32(CCCD_MONT_BASE, kMulN0Prime) = compute_n0_prime(mod[0]);
  volatile uint32_t *const reg_n = (volatile uint32_t *)(CCCD_MONT_BASE + kMulNBase);
  for (size_t i = 0; i < 8; ++i) {
    reg_n[i] = mod[i];
  }
  return true;
}

static bool mont_mul256(const uint32_t a[8], const uint32_t b[8], uint32_t res[8]) {
  volatile uint32_t *const status_reg = (volatile uint32_t *)(CCCD_MONT_BASE + kMulStatus);
  volatile uint32_t *const ctrl_reg = (volatile uint32_t *)(CCCD_MONT_BASE + kMulCtrl);
  volatile uint32_t *const reg_a = (volatile uint32_t *)(CCCD_MONT_BASE + kMulABase);
  volatile uint32_t *const reg_b = (volatile uint32_t *)(CCCD_MONT_BASE + kMulBBase);
  volatile uint32_t *const reg_res = (volatile uint32_t *)(CCCD_MONT_BASE + kMulResBase);

  if ((*status_reg & kMulReadyBit) == 0 && !mont_wait_ready()) {
    return false;
  }
  for (size_t i = 0; i < 8; ++i) {
    reg_a[i] = a[i];
    reg_b[i] = b[i];
  }
  *ctrl_reg = kMulStartBit;
  if (!mont_wait_ready()) {
    return false;
  }
  for (size_t i = 0; i < 8; ++i) {
    res[i] = reg_res[i];
  }
  return true;
}

static bool mont_sq_n(const uint32_t in[8], unsigned count, uint32_t out[8]) {
  u256_copy(out, in);
  for (unsigned i = 0; i < count; ++i) {
    if (!mont_mul256(out, out, out)) {
      return false;
    }
  }
  return true;
}

// Computes z^(p-2) mod p in Montgomery domain using a P-256 addition chain.
static bool p256_inv_mod_p(const uint32_t z[8], uint32_t out[8]) {
  uint32_t t2[8], t4[8], t6[8], t8[8], t14[8], t16[8], t30[8], t32[8], acc[8];

  if (!mont_sq_n(z, 1, t2) || !mont_mul256(t2, z, t2)) return false;
  if (!mont_sq_n(t2, 2, t4) || !mont_mul256(t4, t2, t4)) return false;
  if (!mont_sq_n(t4, 4, t8) || !mont_mul256(t8, t4, t8)) return false;
  if (!mont_sq_n(t8, 8, t16) || !mont_mul256(t16, t8, t16)) return false;
  if (!mont_sq_n(t16, 16, t32) || !mont_mul256(t32, t16, t32)) return false;
  if (!mont_sq_n(t32, 32, acc) || !mont_mul256(acc, z, acc)) return false;
  if (!mont_sq_n(acc, 128, acc) || !mont_mul256(acc, t32, acc)) return false;
  if (!mont_sq_n(acc, 32, acc) || !mont_mul256(acc, t32, acc)) return false;
  if (!mont_sq_n(t4, 2, t6) || !mont_mul256(t6, t2, t6)) return false;
  if (!mont_sq_n(t8, 6, t14) || !mont_mul256(t14, t6, t14)) return false;
  if (!mont_sq_n(t16, 14, t30) || !mont_mul256(t30, t14, t30)) return false;
  if (!mont_sq_n(acc, 30, acc) || !mont_mul256(acc, t30, acc)) return false;
  if (!mont_sq_n(acc, 2, acc)) return false;
  return mont_mul256(acc, z, out);
}

static bool mont_pow(const uint32_t base_mont[8], const uint32_t exp[8],
                     const uint32_t one_mont[8], uint32_t out_mont[8]) {
  uint32_t acc[8];
  u256_copy(acc, one_mont);
  for (int bit = 255; bit >= 0; --bit) {
    if (!mont_mul256(acc, acc, acc)) {
      return false;
    }
    if (((exp[bit >> 5] >> (bit & 31)) & 1u) != 0) {
      if (!mont_mul256(acc, base_mont, acc)) {
        return false;
      }
    }
  }
  u256_copy(out_mont, acc);
  return true;
}

typedef struct {
  uint32_t x[8];
  uint32_t y[8];
  uint32_t z[8];
  bool inf;
} JacPoint;

static void point_copy(JacPoint *dst, const JacPoint *src) {
  u256_copy(dst->x, src->x);
  u256_copy(dst->y, src->y);
  u256_copy(dst->z, src->z);
  dst->inf = src->inf;
}

static bool point_randomize(JacPoint *p, const uint32_t lam[8],
                            const uint32_t lam2[8], const uint32_t lam3[8]) {
  if (p->inf) {
    return true;
  }
  return mont_mul256(p->x, lam2, p->x) &&
         mont_mul256(p->y, lam3, p->y) &&
         mont_mul256(p->z, lam, p->z);
}

// Jacobian doubling for a = -3 (EFD dbl-2001-b): 8 MontMul calls.
static bool point_double(const JacPoint *p, JacPoint *out) {
  if (p->inf || u256_is_zero(p->y) || u256_is_zero(p->z)) {
    out->inf = true;
    return true;
  }

  uint32_t delta[8], gamma[8], beta[8], t1[8], t2[8], alpha[8];
  uint32_t x3[8], y3[8], z3[8], beta4[8], beta8[8], gamma2[8];

  if (!mont_mul256(p->z, p->z, delta)) return false;
  if (!mont_mul256(p->y, p->y, gamma)) return false;
  if (!mont_mul256(p->x, gamma, beta)) return false;

  mod_sub(t1, p->x, delta, kP256P);
  mod_add(t2, p->x, delta, kP256P);
  if (!mont_mul256(t1, t2, alpha)) return false;
  mod_add(t1, alpha, alpha, kP256P);
  mod_add(alpha, t1, alpha, kP256P);

  if (!mont_mul256(alpha, alpha, x3)) return false;
  mod_add(t1, beta, beta, kP256P);
  mod_add(beta4, t1, t1, kP256P);
  mod_add(beta8, beta4, beta4, kP256P);
  mod_sub(x3, x3, beta8, kP256P);

  if (!mont_mul256(p->y, p->z, z3)) return false;
  mod_add(z3, z3, z3, kP256P);

  mod_sub(t1, beta4, x3, kP256P);
  if (!mont_mul256(alpha, t1, y3)) return false;
  if (!mont_mul256(gamma, gamma, gamma2)) return false;
  mod_add(t1, gamma2, gamma2, kP256P);
  mod_add(t1, t1, t1, kP256P);
  mod_add(t1, t1, t1, kP256P);
  mod_sub(y3, y3, t1, kP256P);

  u256_copy(out->x, x3);
  u256_copy(out->y, y3);
  u256_copy(out->z, z3);
  out->inf = false;
  return true;
}

// Mixed Jacobian + affine addition (p2 has z == R mod p): 11 MontMul calls.
static bool point_add_mixed(const JacPoint *p1, const uint32_t x2[8],
                            const uint32_t y2[8], JacPoint *out) {
  if (p1->inf) {
    u256_copy(out->x, x2);
    u256_copy(out->y, y2);
    u256_copy(out->z, kP256RModP);
    out->inf = false;
    return true;
  }

  uint32_t z1z1[8], u2[8], s2[8], h[8], r[8];
  uint32_t hh[8], hhh[8], v[8], x3[8], y3[8], z3[8], t1[8];

  if (!mont_mul256(p1->z, p1->z, z1z1)) return false;
  if (!mont_mul256(x2, z1z1, u2)) return false;
  if (!mont_mul256(p1->z, z1z1, t1)) return false;
  if (!mont_mul256(y2, t1, s2)) return false;

  mod_sub(h, u2, p1->x, kP256P);
  mod_sub(r, s2, p1->y, kP256P);
  if (u256_is_zero(h)) {
    if (u256_is_zero(r)) {
      return point_double(p1, out);
    }
    out->inf = true;
    return true;
  }

  if (!mont_mul256(h, h, hh)) return false;
  if (!mont_mul256(h, hh, hhh)) return false;
  if (!mont_mul256(p1->x, hh, v)) return false;

  if (!mont_mul256(r, r, x3)) return false;
  mod_sub(x3, x3, hhh, kP256P);
  mod_add(t1, v, v, kP256P);
  mod_sub(x3, x3, t1, kP256P);

  mod_sub(t1, v, x3, kP256P);
  if (!mont_mul256(r, t1, y3)) return false;
  if (!mont_mul256(p1->y, hhh, t1)) return false;
  mod_sub(y3, y3, t1, kP256P);

  if (!mont_mul256(p1->z, h, z3)) return false;

  u256_copy(out->x, x3);
  u256_copy(out->y, y3);
  u256_copy(out->z, z3);
  out->inf = false;
  return true;
}

// General Jacobian addition: 16 MontMul calls.
static bool point_add_jac(const JacPoint *p1, const JacPoint *p2, JacPoint *out) {
  if (p1->inf) {
    point_copy(out, p2);
    return true;
  }
  if (p2->inf) {
    point_copy(out, p1);
    return true;
  }

  uint32_t z1z1[8], z2z2[8], u1[8], u2[8], s1[8], s2[8];
  uint32_t h[8], r[8], hh[8], hhh[8], v[8], x3[8], y3[8], z3[8], t1[8];

  if (!mont_mul256(p1->z, p1->z, z1z1)) return false;
  if (!mont_mul256(p2->z, p2->z, z2z2)) return false;
  if (!mont_mul256(p1->x, z2z2, u1)) return false;
  if (!mont_mul256(p2->x, z1z1, u2)) return false;
  if (!mont_mul256(p2->z, z2z2, t1)) return false;
  if (!mont_mul256(p1->y, t1, s1)) return false;
  if (!mont_mul256(p1->z, z1z1, t1)) return false;
  if (!mont_mul256(p2->y, t1, s2)) return false;

  mod_sub(h, u2, u1, kP256P);
  mod_sub(r, s2, s1, kP256P);
  if (u256_is_zero(h)) {
    if (u256_is_zero(r)) {
      return point_double(p1, out);
    }
    out->inf = true;
    return true;
  }

  if (!mont_mul256(h, h, hh)) return false;
  if (!mont_mul256(h, hh, hhh)) return false;
  if (!mont_mul256(u1, hh, v)) return false;

  if (!mont_mul256(r, r, x3)) return false;
  mod_sub(x3, x3, hhh, kP256P);
  mod_add(t1, v, v, kP256P);
  mod_sub(x3, x3, t1, kP256P);

  mod_sub(t1, v, x3, kP256P);
  if (!mont_mul256(r, t1, y3)) return false;
  if (!mont_mul256(s1, hhh, t1)) return false;
  mod_sub(y3, y3, t1, kP256P);

  if (!mont_mul256(p1->z, p2->z, t1)) return false;
  if (!mont_mul256(t1, h, z3)) return false;

  u256_copy(out->x, x3);
  u256_copy(out->y, y3);
  u256_copy(out->z, z3);
  out->inf = false;
  return true;
}

static bool verify_signature(const volatile manifest_t *manifest, const uint32_t digest[8],
                             const uint32_t rand_words[12]) {
  uint32_t sig_r[8], sig_s[8];
  for (size_t i = 0; i < 8; ++i) {
    sig_r[i] = manifest->r[i];
    sig_s[i] = manifest->s[i];
  }

  // 1. Validate signature range (1 <= r, s < n) and public key range (0 <= x, y < p).
  if (u256_is_zero(sig_r) || u256_gte(sig_r, kP256N) ||
      u256_is_zero(sig_s) || u256_gte(sig_s, kP256N) ||
      u256_gte(kBootPublicX, kP256P) || u256_gte(kBootPublicY, kP256P)) {
    return false;
  }

  // 2. Check public key is on P-256: y^2 == x^3 - 3*x + b (mod p).
  uint32_t qx_m[8], qy_m[8], b_m[8], lhs[8], rhs[8], x2[8], x3[8], three_x[8];
  if (!mont_set_modulus(kP256P) ||
      !mont_mul256(kBootPublicX, kP256R2ModP, qx_m) ||
      !mont_mul256(kBootPublicY, kP256R2ModP, qy_m) ||
      !mont_mul256(kP256B, kP256R2ModP, b_m) ||
      !mont_mul256(qy_m, qy_m, lhs) ||
      !mont_mul256(qx_m, qx_m, x2) ||
      !mont_mul256(x2, qx_m, x3)) {
    return false;
  }
  mod_add(three_x, qx_m, qx_m, kP256P);
  mod_add(three_x, three_x, qx_m, kP256P);
  mod_sub(rhs, x3, three_x, kP256P);
  mod_add(rhs, rhs, b_m, kP256P);
  if (!u256_equal(lhs, rhs)) {
    return false;
  }

  // 3. Compute scalars mod n: w = s^(-1), u1 = digest*w, u2 = r*w (mod n).
  uint32_t s_m[8], w_m[8], z_red[8], z_m[8], r_m[8], u1_m[8], u2_m[8], u1[8], u2[8];
  if (!mont_set_modulus(kP256N) ||
      !mont_mul256(sig_s, kP256R2ModN, s_m) ||
      !mont_pow(s_m, kP256NMinus2, kP256RModN, w_m)) {
    return false;
  }
  u256_copy(z_red, digest);
  if (u256_gte(z_red, kP256N)) {
    mod_sub(z_red, z_red, kP256N, kP256N);
  }
  if (!mont_mul256(z_red, kP256R2ModN, z_m) ||
      !mont_mul256(sig_r, kP256R2ModN, r_m) ||
      !mont_mul256(z_m, w_m, u1_m) ||
      !mont_mul256(r_m, w_m, u2_m) ||
      !mont_mul256(u1_m, kOne, u1) ||
      !mont_mul256(u2_m, kOne, u2)) {
    return false;
  }

  // 4. Compute R = u1*G + u2*Q in Montgomery domain mod p via Shamir's trick,
  //    with Jacobian coordinate randomization seeded from CSRNG.
  uint32_t gx_m[8], gy_m[8], lam[8], lam_m[8], lam2_m[8], lam3_m[8];
  if (!mont_set_modulus(kP256P) ||
      !mont_mul256(kP256Gx, kP256R2ModP, gx_m) ||
      !mont_mul256(kP256Gy, kP256R2ModP, gy_m)) {
    return false;
  }

  u256_copy(lam, rand_words);
  if (u256_gte(lam, kP256P)) {
    mod_sub(lam, lam, kP256P, kP256P);
  }
  if (u256_is_zero(lam)) {
    lam[0] = 1u;
  }
  if (!mont_mul256(lam, kP256R2ModP, lam_m) ||
      !mont_mul256(lam_m, lam_m, lam2_m) ||
      !mont_mul256(lam2_m, lam_m, lam3_m)) {
    return false;
  }

  JacPoint pt_g, pt_h, acc;
  u256_copy(pt_g.x, gx_m);
  u256_copy(pt_g.y, gy_m);
  u256_copy(pt_g.z, kP256RModP);
  pt_g.inf = false;
  if (!point_add_mixed(&pt_g, qx_m, qy_m, &pt_h) ||
      !point_randomize(&pt_h, lam_m, lam2_m, lam3_m)) {
    return false;
  }

  acc.inf = true;
  bool randomized = false;
  for (int bit = 255; bit >= 0; --bit) {
    if (!point_double(&acc, &acc)) return false;
    const unsigned b1 = (u1[bit >> 5] >> (bit & 31)) & 1u;
    const unsigned b2 = (u2[bit >> 5] >> (bit & 31)) & 1u;
    const unsigned sel = (b1 << 1) | b2;
    if (sel == 1u) {
      if (!point_add_mixed(&acc, qx_m, qy_m, &acc)) return false;
    } else if (sel == 2u) {
      if (!point_add_mixed(&acc, gx_m, gy_m, &acc)) return false;
    } else if (sel == 3u) {
      if (!point_add_jac(&acc, &pt_h, &acc)) return false;
    }
    if (!randomized && !acc.inf) {
      if (!point_randomize(&acc, lam_m, lam2_m, lam3_m)) return false;
      randomized = true;
    }
  }

  if (acc.inf || u256_is_zero(acc.z)) {
    return false;
  }

  // 5. Recover affine x = X / Z^2 (mod p) and reduce mod n.
  uint32_t z_inv[8], z_inv2[8], rx_m[8], rx[8];
  if (!p256_inv_mod_p(acc.z, z_inv) ||
      !mont_mul256(z_inv, z_inv, z_inv2) ||
      !mont_mul256(acc.x, z_inv2, rx_m) ||
      !mont_mul256(rx_m, kOne, rx)) {
    return false;
  }
  if (u256_gte(rx, kP256N)) {
    mod_sub(rx, rx, kP256N, kP256N);
  }

  random_jitter(rand_words[9]);
  return u256_equal(rx, sig_r);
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
  uint32_t rand_words[12];
  bool valid = lock_flash();
  if (valid) {
    const uint32_t size = manifest->image_bytes;
    valid = manifest->magic == kManifestMagic && manifest->format == kManifestVersion &&
            manifest->entry_offset == CCCD_FLASH_ENTRY - CCCD_FLASH_BASE &&
            size >= manifest->entry_offset + sizeof(uint32_t) && size <= kManifestOffset &&
            size % sizeof(uint32_t) == 0 &&
            hash_image((const volatile uint8_t *)manifest, size, digest) &&
            csrng_generate_words(rand_words);
    if (valid) {
      random_jitter(rand_words[8]);
      valid = verify_signature(manifest, digest, rand_words);
    }
    if (valid) {
      random_jitter(rand_words[10]);
      valid = restrict_execution(size);
    }
  }
  boot_log(valid ? "SECURE_BOOT_OK\r\n" : "SECURE_BOOT_FAIL\r\n");
  return valid;
}
