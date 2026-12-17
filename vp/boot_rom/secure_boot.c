#include "secure_boot.h"

#include <stddef.h>
#include <stdint.h>

#include "boot_key.h"
#include "cccd.h"
#include "uart_boot.h"

enum {
  kScalarWords = 8u,
  kCsrngBlockWords = 4u,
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

_Static_assert(__builtin_offsetof(manifest_t, r) == 16u && sizeof(manifest_t) == 80u,
               "Manifest layout must match sign_fw.py");
_Static_assert(kVerifiedFlagOffset >= kManifestOffset + sizeof(manifest_t),
               "VERIFIED flag must not overlap manifest");
_Static_assert((kVerifiedFlagOffset % FLASH_CTRL_PARAM_REG_BUS_PGM_RES_BYTES) == 0u,
               "VERIFIED flag must be aligned to flash program window");
_Static_assert(kVerifiedFlagOffset + 2u * sizeof(uint32_t) <= CCCD_FLASH_SIZE,
               "VERIFIED flag must fit inside flash");
_Static_assert(CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE <= FLASH_CTRL_MP_REGION_SIZE_MASK,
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

static bool wait_bits(__I uint32_t *reg, uint32_t mask, uint32_t value, uint32_t errors) {
  for (unsigned i = 0; i < kPollLimit; ++i) {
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

static void random_jitter(uint32_t seed) {
  uint32_t delay = seed & 0xFFu;
  while (delay-- != 0u) {
    __asm__ volatile("nop");
  }
}

static void boot_log(const char *message) {
  boot_uart1_log(message);
}

static uint64_t read_mcycle64(void) {
  uint32_t hi1;
  uint32_t lo;
  uint32_t hi2;
  do {
    __asm__ volatile("csrr %0, mcycleh" : "=r"(hi1));
    __asm__ volatile("csrr %0, mcycle" : "=r"(lo));
    __asm__ volatile("csrr %0, mcycleh" : "=r"(hi2));
  } while (hi1 != hi2);
  return ((uint64_t)hi1 << 32) | lo;
}

static uint64_t u64_divmod_u32(uint64_t num, uint32_t den, uint32_t *rem_out) {
  uint64_t quot = 0u;
  uint64_t rem = 0u;
  if (den == 0u) {
    if (rem_out != NULL) {
      *rem_out = 0u;
    }
    return 0u;
  }
  for (unsigned i = 0; i < 64u; ++i) {
    rem = (rem << 1) | (uint64_t)((num >> 63) & 1u);
    num <<= 1;
    quot <<= 1;
    if (rem >= (uint64_t)den) {
      rem -= (uint64_t)den;
      quot |= 1u;
    }
  }
  if (rem_out != NULL) {
    *rem_out = (uint32_t)rem;
  }
  return quot;
}

static uint64_t u64_div_u32(uint64_t num, uint32_t den) {
  return u64_divmod_u32(num, den, NULL);
}

static char *append_str(char *dst, const char *src) {
  while (*src != '\0') {
    *dst++ = *src++;
  }
  return dst;
}

static char *append_u64(char *dst, uint64_t val) {
  char tmp[20];
  unsigned len = 0u;
  do {
    uint32_t digit = 0u;
    val = u64_divmod_u32(val, 10u, &digit);
    tmp[len++] = (char)('0' + digit);
  } while (val != 0u);
  while (len > 0u) {
    *dst++ = tmp[--len];
  }
  return dst;
}

static void boot_progress(unsigned pct) {
  if (pct > 100u) {
    pct = 100u;
  }
  char line[48];
  char *p = line;
  *p++ = '\r';
  p = append_str(p, "Verifying: [");
  const unsigned filled = (pct * 24u) / 100u;
  for (unsigned i = 0; i < 24u; ++i) {
    *p++ = i < filled ? '#' : '-';
  }
  *p++ = ']';
  *p++ = ' ';
  if (pct >= 100u) {
    *p++ = '1';
    *p++ = '0';
    *p++ = '0';
  } else {
    *p++ = ' ';
    *p++ = pct >= 10u ? (char)('0' + (pct / 10u)) : ' ';
    *p++ = (char)('0' + (pct % 10u));
  }
  *p++ = '%';
  *p = '\0';
  boot_log(line);
}

static void boot_log_result(const char *status, uint64_t start_cycles) {
  const uint64_t elapsed = read_mcycle64() - start_cycles;
  const uint64_t ms = u64_div_u32(elapsed * (uint64_t)1000u, CCCD_CLOCK_HZ);
  char buf[96];
  char *p = buf;
  p = append_str(p, status);
  p = append_str(p, " (");
  p = append_u64(p, elapsed);
  p = append_str(p, " cycles, ");
  p = append_u64(p, ms);
  p = append_str(p, " ms)\r\n");
  *p = '\0';
  boot_log(buf);
}

static bool write_verified_flag(void) {
  if (!wait_bits(&FLASH_CTRL->CTRL_REGWEN, FLASH_CTRL_CTRL_REGWEN_EN,
                 FLASH_CTRL_CTRL_REGWEN_EN, 0u)) {
    return false;
  }
  if ((FLASH_CTRL->REGION_CFG_REGWEN[0] & FLASH_CTRL_REGION_CFG_REGWEN_EN) == 0u) {
    return false;
  }

  const uint32_t bounds = CCCD_FIELD_PREP(FLASH_CTRL_MP_REGION_SIZE_MASK,
                                          FLASH_CTRL_MP_REGION_SIZE_POS,
                                          CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE);
  uint32_t config = FLASH_CTRL_MP_REGION_CFG_RESVAL;
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_RD_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_RD_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_PROG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_PROG_EN_POS, CCCD_MUBI4_TRUE);

  FLASH_CTRL->MP_REGION[0] = bounds;
  FLASH_CTRL->MP_REGION_CFG[0] = config;

  FLASH_CTRL->OP_STATUS = 0u;
  FLASH_CTRL->ADDR = kVerifiedFlagOffset;
  uint32_t control = CCCD_FIELD_SET(FLASH_CTRL_CONTROL_RESVAL,
                                    FLASH_CTRL_CONTROL_OP_MASK,
                                    FLASH_CTRL_CONTROL_OP_POS,
                                    FLASH_CTRL_CONTROL_OP_PROG);
  control = CCCD_FIELD_SET(control, FLASH_CTRL_CONTROL_NUM_MASK,
                           FLASH_CTRL_CONTROL_NUM_POS, 1u);  // 2 words = 8 bytes.
  control |= FLASH_CTRL_CONTROL_START;
  FLASH_CTRL->CONTROL = control;

  const uint32_t flag_words[2] = {kVerifiedMagic0, kVerifiedMagic1};
  for (unsigned i = 0; i < 2u; ++i) {
    if (!wait_bits(&FLASH_CTRL->STATUS, FLASH_CTRL_STATUS_PROG_FULL, 0u, 0u)) {
      return false;
    }
    FLASH_CTRL->PROG_FIFO = flag_words[i];
  }

  if (!wait_bits(&FLASH_CTRL->OP_STATUS, FLASH_CTRL_OP_STATUS_DONE,
                 FLASH_CTRL_OP_STATUS_DONE, 0u)) {
    return false;
  }
  const uint32_t result = FLASH_CTRL->OP_STATUS;
  FLASH_CTRL->OP_STATUS = 0u;
  return (result & FLASH_CTRL_OP_STATUS_ERR) == 0u;
}

static bool lock_flash(void) {
  if (!wait_bits(&FLASH_CTRL->CTRL_REGWEN, FLASH_CTRL_CTRL_REGWEN_EN,
                 FLASH_CTRL_CTRL_REGWEN_EN, 0u)) {
    return false;
  }
  // The first region has priority. Leave program/erase disabled and lock it
  // over all pages, including the manifest. Bank erase has a separate lock.
  const uint32_t bounds = CCCD_FIELD_PREP(FLASH_CTRL_MP_REGION_SIZE_MASK,
                                          FLASH_CTRL_MP_REGION_SIZE_POS,
                                          CCCD_FLASH_SIZE / CCCD_FLASH_PAGE_SIZE);
  uint32_t config = FLASH_CTRL_MP_REGION_CFG_RESVAL;
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_EN_POS, CCCD_MUBI4_TRUE);
  config = CCCD_FIELD_SET(config, FLASH_CTRL_MP_REGION_CFG_RD_EN_MASK,
                          FLASH_CTRL_MP_REGION_CFG_RD_EN_POS, CCCD_MUBI4_TRUE);

  FLASH_CTRL->MP_REGION[0] = bounds;
  FLASH_CTRL->MP_REGION_CFG[0] = config;
  FLASH_CTRL->REGION_CFG_REGWEN[0] = 0u;
  FLASH_CTRL->BANK_CFG_REGWEN = 0u;
  return FLASH_CTRL->MP_REGION[0] == bounds &&
         FLASH_CTRL->MP_REGION_CFG[0] == config &&
         FLASH_CTRL->REGION_CFG_REGWEN[0] == 0u &&
         FLASH_CTRL->BANK_CFG_REGWEN == 0u &&
         FLASH_CTRL->MP_BANK_CFG_SHADOWED == 0u;
}

static bool hash_image(const volatile uint8_t *header, uint32_t size, uint32_t digest[8]) {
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
  if (!wait_bits(&HMAC->INTR_STATE, HMAC_INTR_HMAC_DONE, HMAC_INTR_HMAC_DONE,
                 HMAC_INTR_HMAC_ERR)) {
    return false;
  }
  // SHA outputs most-significant word first; ECDSA/Montgomery uses low word first.
  for (unsigned i = 0; i < kScalarWords; ++i) {
    digest[i] = HMAC->DIGEST[kScalarWords - 1u - i];
  }
  HMAC->INTR_STATE = HMAC_INTR_HMAC_DONE;
  HMAC->CFG = HMAC_CFG_RESVAL;
  return true;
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

static bool csrng_generate_words(uint32_t words[12]) {
  ENTROPY_SRC->CONF = CCCD_FIELD_SET(ENTROPY_SRC_CONF_RESVAL,
                                     ENTROPY_SRC_CONF_FIPS_ENABLE_MASK,
                                     ENTROPY_SRC_CONF_FIPS_ENABLE_POS,
                                     CCCD_MUBI4_TRUE);
  ENTROPY_SRC->MODULE_ENABLE = CCCD_MUBI4_TRUE;

  if (CSRNG->REGWEN == 0u) {
    return false;
  }
  uint32_t ctrl = CCCD_FIELD_SET(CSRNG_CTRL_RESVAL, CSRNG_CTRL_ENABLE_MASK,
                                 CSRNG_CTRL_ENABLE_POS, CCCD_MUBI4_TRUE);
  ctrl = CCCD_FIELD_SET(ctrl, CSRNG_CTRL_SW_APP_ENABLE_MASK,
                        CSRNG_CTRL_SW_APP_ENABLE_POS, CCCD_MUBI4_TRUE);
  CSRNG->CTRL = ctrl;

  if (!csrng_submit(csrng_command(kCsrngInstantiate, 0u)) || !csrng_complete()) {
    return false;
  }

  const uint32_t blocks = 3u;  // 3 * 4 = 12 words (8 for Jacobian lambda + jitter seeds).
  if (!csrng_submit(csrng_command(kCsrngGenerate, blocks))) {
    return false;
  }

  for (unsigned blk = 0; blk < blocks; ++blk) {
    bool ready = false;
    for (unsigned i = 0; i < kPollLimit; ++i) {
      const uint32_t cmd_sts = CSRNG->SW_CMD_STS;
      if ((cmd_sts & CSRNG_SW_CMD_STS_CMD_ACK) != 0u &&
          CCCD_FIELD_GET(cmd_sts, CSRNG_SW_CMD_STS_CMD_STS_MASK,
                         CSRNG_SW_CMD_STS_CMD_STS_POS) != CSRNG_SW_CMD_STS_CMD_STS_SUCCESS) {
        return false;
      }
      if ((CSRNG->GENBITS_VLD & CSRNG_GENBITS_VLD_GENBITS_VLD) != 0u) {
        ready = true;
        break;
      }
    }
    if (!ready) {
      return false;
    }
    for (unsigned w = 0; w < kCsrngBlockWords; ++w) {
      words[blk * kCsrngBlockWords + w] = CSRNG->GENBITS;
    }
  }

  if (!csrng_complete()) {
    return false;
  }
  const bool ok = csrng_submit(csrng_command(kCsrngUninstantiate, 0u)) && csrng_complete();
  // Return CSRNG and entropy_src to disabled reset state so firmware can
  // cleanly re-initialize them with its own configuration (e.g. EDN/AES).
  CSRNG->CTRL = CSRNG_CTRL_RESVAL;
  ENTROPY_SRC->MODULE_ENABLE = ENTROPY_SRC_MODULE_ENABLE_RESVAL;
  ENTROPY_SRC->CONF = ENTROPY_SRC_CONF_RESVAL;
  return ok;
}

static void u256_copy(uint32_t dst[8], const uint32_t src[8]) {
  for (size_t i = 0; i < 8u; ++i) {
    dst[i] = src[i];
  }
}

static bool u256_is_zero(const uint32_t a[8]) {
  uint32_t acc = 0u;
  for (size_t i = 0; i < 8u; ++i) {
    acc |= a[i];
  }
  return acc == 0u;
}

static bool u256_equal(const uint32_t a[8], const uint32_t b[8]) {
  uint32_t diff = 0u;
  for (size_t i = 0; i < 8u; ++i) {
    diff |= a[i] ^ b[i];
  }
  return diff == 0u;
}

static bool u256_gte(const uint32_t a[8], const uint32_t b[8]) {
  for (size_t i = 8u; i > 0u; --i) {
    if (a[i - 1u] != b[i - 1u]) {
      return a[i - 1u] > b[i - 1u];
    }
  }
  return true;
}

static void mod_add(uint32_t out[8], const uint32_t a[8], const uint32_t b[8],
                    const uint32_t mod[8]) {
  uint32_t carry = 0u;
  for (size_t i = 0; i < 8u; ++i) {
    const uint32_t ai = a[i];
    const uint32_t s1 = ai + b[i];
    const uint32_t s2 = s1 + carry;
    carry = (uint32_t)(s1 < ai) + (uint32_t)(s2 < s1);
    out[i] = s2;
  }
  if (carry != 0u || u256_gte(out, mod)) {
    uint32_t borrow = 0u;
    for (size_t i = 0; i < 8u; ++i) {
      const uint32_t oi = out[i];
      const uint32_t d1 = oi - mod[i];
      const uint32_t d2 = d1 - borrow;
      borrow = (uint32_t)(oi < mod[i]) + (uint32_t)(d1 < borrow);
      out[i] = d2;
    }
  }
}

static void mod_sub(uint32_t out[8], const uint32_t a[8], const uint32_t b[8],
                    const uint32_t mod[8]) {
  uint32_t borrow = 0u;
  for (size_t i = 0; i < 8u; ++i) {
    const uint32_t ai = a[i];
    const uint32_t d1 = ai - b[i];
    const uint32_t d2 = d1 - borrow;
    borrow = (uint32_t)(ai < b[i]) + (uint32_t)(d1 < borrow);
    out[i] = d2;
  }
  if (borrow != 0u) {
    uint32_t carry = 0u;
    for (size_t i = 0; i < 8u; ++i) {
      const uint32_t oi = out[i];
      const uint32_t s1 = oi + mod[i];
      const uint32_t s2 = s1 + carry;
      carry = (uint32_t)(s1 < oi) + (uint32_t)(s2 < s1);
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
    if ((MONT->MUL_STATUS & MONT_MUL_STATUS_READY) != 0u) {
      return true;
    }
  }
  return false;
}

static bool mont_set_modulus(const uint32_t mod[8]) {
  if (!mont_wait_ready()) {
    return false;
  }
  MONT->MUL_N0_PRIME = compute_n0_prime(mod[0]);
  for (size_t i = 0; i < 8u; ++i) {
    MONT->MUL_N[i] = mod[i];
  }
  return true;
}

static bool mont_mul256(const uint32_t a[8], const uint32_t b[8], uint32_t res[8]) {
  if ((MONT->MUL_STATUS & MONT_MUL_STATUS_READY) == 0u && !mont_wait_ready()) {
    return false;
  }
  for (size_t i = 0; i < 8u; ++i) {
    MONT->MUL_A[i] = a[i];
    MONT->MUL_B[i] = b[i];
  }
  MONT->MUL_CTRL = MONT_MUL_CTRL_START;
  if (!mont_wait_ready()) {
    return false;
  }
  for (size_t i = 0; i < 8u; ++i) {
    res[i] = MONT->MUL_RES[i];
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

  if (!mont_sq_n(z, 1u, t2) || !mont_mul256(t2, z, t2)) return false;
  if (!mont_sq_n(t2, 2u, t4) || !mont_mul256(t4, t2, t4)) return false;
  if (!mont_sq_n(t4, 4u, t8) || !mont_mul256(t8, t4, t8)) return false;
  if (!mont_sq_n(t8, 8u, t16) || !mont_mul256(t16, t8, t16)) return false;
  if (!mont_sq_n(t16, 16u, t32) || !mont_mul256(t32, t16, t32)) return false;
  if (!mont_sq_n(t32, 32u, acc) || !mont_mul256(acc, z, acc)) return false;
  if (!mont_sq_n(acc, 128u, acc) || !mont_mul256(acc, t32, acc)) return false;
  if (!mont_sq_n(acc, 32u, acc) || !mont_mul256(acc, t32, acc)) return false;
  if (!mont_sq_n(t4, 2u, t6) || !mont_mul256(t6, t2, t6)) return false;
  if (!mont_sq_n(t8, 6u, t14) || !mont_mul256(t14, t6, t14)) return false;
  if (!mont_sq_n(t16, 14u, t30) || !mont_mul256(t30, t14, t30)) return false;
  if (!mont_sq_n(acc, 30u, acc) || !mont_mul256(acc, t30, acc)) return false;
  if (!mont_sq_n(acc, 2u, acc)) return false;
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
    if (((exp[(unsigned)bit >> 5] >> ((unsigned)bit & 31u)) & 1u) != 0u) {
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
  for (size_t i = 0; i < 8u; ++i) {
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
  boot_progress(5u);

  // 3. Compute scalars mod n: w = s^(-1), u1 = digest*w, u2 = r*w (mod n).
  uint32_t s_m[8], w_m[8], z_red[8], z_m[8], r_m[8], u1_m[8], u2_m[8], u1[8], u2[8];
  if (!mont_set_modulus(kP256N) ||
      !mont_mul256(sig_s, kP256R2ModN, s_m) ||
      !mont_pow(s_m, kP256NMinus2, kP256RModN, w_m)) {
    return false;
  }
  boot_progress(15u);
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
    const unsigned b1 = (u1[(unsigned)bit >> 5] >> ((unsigned)bit & 31u)) & 1u;
    const unsigned b2 = (u2[(unsigned)bit >> 5] >> ((unsigned)bit & 31u)) & 1u;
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
    if ((bit & 15) == 0) {
      const unsigned step = (unsigned)(255 - bit) >> 4;
      boot_progress(20u + step * 5u);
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
  boot_progress(100u);

  random_jitter(rand_words[9]);
  return u256_equal(rx, sig_r);
}

static bool restrict_execution(uint32_t image_bytes) {
  const uintptr_t first = (uintptr_t)CCCD_FLASH_BASE >> 2;
  const uintptr_t last = (uintptr_t)(CCCD_FLASH_BASE + image_bytes) >> 2;
  const uintptr_t flash_end = (uintptr_t)(CCCD_FLASH_BASE + CCCD_FLASH_SIZE) >> 2;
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
  const uint64_t start_cycles = read_mcycle64();
  const volatile manifest_t *const manifest =
      (const volatile manifest_t *)(uintptr_t)(CCCD_FLASH_BASE + kManifestOffset);
  const uint32_t size = manifest->image_bytes;
  const bool header_valid =
      manifest->magic == kManifestMagic && manifest->format == kManifestVersion &&
      manifest->entry_offset == CCCD_FLASH_ENTRY - CCCD_FLASH_BASE &&
      size >= manifest->entry_offset + sizeof(uint32_t) && size <= kManifestOffset &&
      (size % sizeof(uint32_t)) == 0u;

  if (!header_valid) {
    (void)lock_flash();
    boot_log_result("SECURE_BOOT_FAIL", start_cycles);
    return false;
  }

  const volatile uint32_t *const verified_flag =
      (const volatile uint32_t *)(uintptr_t)(CCCD_FLASH_BASE + kVerifiedFlagOffset);
  if (verified_flag[0] == kVerifiedMagic0 && verified_flag[1] == kVerifiedMagic1) {
    const bool valid = lock_flash() && restrict_execution(size);
    boot_log_result(valid ? "SECURE_BOOT_FAST_OK" : "SECURE_BOOT_FAIL", start_cycles);
    return valid;
  }

  boot_progress(0u);

  uint32_t digest[kScalarWords];
  uint32_t rand_words[12];
  bool valid = hash_image((const volatile uint8_t *)manifest, size, digest) &&
               csrng_generate_words(rand_words);
  if (valid) {
    random_jitter(rand_words[8]);
    valid = verify_signature(manifest, digest, rand_words);
  }
  if (valid) {
    valid = write_verified_flag();
  }
  const bool locked = lock_flash();
  if (valid && locked) {
    random_jitter(rand_words[10]);
    valid = restrict_execution(size);
  } else {
    valid = false;
  }

  boot_log("\r\n");
  boot_log_result(valid ? "SECURE_BOOT_OK" : "SECURE_BOOT_FAIL", start_cycles);
  return valid;
}
