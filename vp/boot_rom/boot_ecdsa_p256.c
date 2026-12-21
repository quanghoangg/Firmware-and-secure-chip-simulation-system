#include "boot_ecdsa_p256.h"

#include <stddef.h>

#include "cccd.h"

enum {
  kMulPollLimit = 10000u,
  kJitterMask = 0xFFu,
};

// NIST P-256 domain parameters in little-endian 32-bit word order (word 0 = LSW).
static const uint32_t kP256P[kBootP256Words] = {
    0xffffffffu, 0xffffffffu, 0xffffffffu, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000001u, 0xffffffffu,
};
static const uint32_t kP256RModP[kBootP256Words] = {
    0x00000001u, 0x00000000u, 0x00000000u, 0xffffffffu,
    0xffffffffu, 0xffffffffu, 0xfffffffeu, 0x00000000u,
};
static const uint32_t kP256R2ModP[kBootP256Words] = {
    0x00000003u, 0x00000000u, 0xffffffffu, 0xfffffffbu,
    0xfffffffeu, 0xffffffffu, 0xfffffffdu, 0x00000004u,
};
static const uint32_t kP256N[kBootP256Words] = {
    0xfc632551u, 0xf3b9cac2u, 0xa7179e84u, 0xbce6faadu,
    0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu,
};
static const uint32_t kP256NMinus2[kBootP256Words] = {
    0xfc63254fu, 0xf3b9cac2u, 0xa7179e84u, 0xbce6faadu,
    0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu,
};
static const uint32_t kP256RModN[kBootP256Words] = {
    0x039cdaafu, 0x0c46353du, 0x58e8617bu, 0x43190552u,
    0x00000000u, 0x00000000u, 0xffffffffu, 0x00000000u,
};
static const uint32_t kP256R2ModN[kBootP256Words] = {
    0xbe79eea2u, 0x83244c95u, 0x49bd6fa6u, 0x4699799cu,
    0x2b6bec59u, 0x2845b239u, 0xf3d95620u, 0x66e12d94u,
};
static const uint32_t kP256B[kBootP256Words] = {
    0x27d2604bu, 0x3bce3c3eu, 0xcc53b0f6u, 0x651d06b0u,
    0x769886bcu, 0xb3ebbd55u, 0xaa3a93e7u, 0x5ac635d8u,
};
static const uint32_t kP256Gx[kBootP256Words] = {
    0xd898c296u, 0xf4a13945u, 0x2deb33a0u, 0x77037d81u,
    0x63a440f2u, 0xf8bce6e5u, 0xe12c4247u, 0x6b17d1f2u,
};
static const uint32_t kP256Gy[kBootP256Words] = {
    0x37bf51f5u, 0xcbb64068u, 0x6b315eceu, 0x2bce3357u,
    0x7c0f9e16u, 0x8ee7eb4au, 0xfe1a7f9bu, 0x4fe342e2u,
};
static const uint32_t kOne[kBootP256Words] = {1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};

typedef struct {
  uint32_t x[kBootP256Words];
  uint32_t y[kBootP256Words];
  uint32_t z[kBootP256Words];
  bool inf;
} JacPoint;

static void report_progress(boot_ecdsa_progress_fn cb, unsigned pct) {
  if (cb != NULL) {
    cb(pct);
  }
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

static void u256_copy(uint32_t dst[kBootP256Words], const uint32_t src[kBootP256Words]) {
  for (size_t i = 0; i < kBootP256Words; ++i) {
    dst[i] = src[i];
  }
}

static bool u256_is_zero(const uint32_t a[kBootP256Words]) {
  uint32_t acc = 0u;
  for (size_t i = 0; i < kBootP256Words; ++i) {
    acc |= a[i];
  }
  return acc == 0u;
}

static bool u256_equal(const uint32_t a[kBootP256Words], const uint32_t b[kBootP256Words]) {
  uint32_t diff = 0u;
  for (size_t i = 0; i < kBootP256Words; ++i) {
    diff |= a[i] ^ b[i];
  }
  return diff == 0u;
}

static bool u256_gte(const uint32_t a[kBootP256Words], const uint32_t b[kBootP256Words]) {
  for (size_t i = kBootP256Words; i > 0u; --i) {
    if (a[i - 1u] != b[i - 1u]) {
      return a[i - 1u] > b[i - 1u];
    }
  }
  return true;
}

static uint32_t u256_add(uint32_t out[kBootP256Words], const uint32_t a[kBootP256Words],
                         const uint32_t b[kBootP256Words]) {
  uint32_t carry = 0u;
  for (size_t i = 0; i < kBootP256Words; ++i) {
    const uint32_t ai = a[i];
    const uint32_t s1 = ai + b[i];
    const uint32_t s2 = s1 + carry;
    carry = (uint32_t)(s1 < ai) + (uint32_t)(s2 < s1);
    out[i] = s2;
  }
  return carry;
}

static uint32_t u256_sub(uint32_t out[kBootP256Words], const uint32_t a[kBootP256Words],
                         const uint32_t b[kBootP256Words]) {
  uint32_t borrow = 0u;
  for (size_t i = 0; i < kBootP256Words; ++i) {
    const uint32_t ai = a[i];
    const uint32_t d1 = ai - b[i];
    const uint32_t d2 = d1 - borrow;
    borrow = (uint32_t)(ai < b[i]) + (uint32_t)(d1 < borrow);
    out[i] = d2;
  }
  return borrow;
}

static void mod_add(uint32_t out[kBootP256Words], const uint32_t a[kBootP256Words],
                    const uint32_t b[kBootP256Words], const uint32_t mod[kBootP256Words]) {
  if (u256_add(out, a, b) != 0u || u256_gte(out, mod)) {
    (void)u256_sub(out, out, mod);
  }
}

static void mod_sub(uint32_t out[kBootP256Words], const uint32_t a[kBootP256Words],
                    const uint32_t b[kBootP256Words], const uint32_t mod[kBootP256Words]) {
  if (u256_sub(out, a, b) != 0u) {
    (void)u256_add(out, out, mod);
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

static bool mont_set_modulus(const uint32_t mod[kBootP256Words]) {
  if (!mont_wait_ready()) {
    return false;
  }
  MONT->MUL_N0_PRIME = compute_n0_prime(mod[0]);
  for (size_t i = 0; i < kBootP256Words; ++i) {
    MONT->MUL_N[i] = mod[i];
  }
  return true;
}

static bool mont_mul256(const uint32_t a[kBootP256Words], const uint32_t b[kBootP256Words],
                        uint32_t res[kBootP256Words]) {
  if ((MONT->MUL_STATUS & MONT_MUL_STATUS_READY) == 0u && !mont_wait_ready()) {
    return false;
  }
  for (size_t i = 0; i < kBootP256Words; ++i) {
    MONT->MUL_A[i] = a[i];
    MONT->MUL_B[i] = b[i];
  }
  MONT->MUL_CTRL = MONT_MUL_CTRL_START;
  if (!mont_wait_ready()) {
    return false;
  }
  for (size_t i = 0; i < kBootP256Words; ++i) {
    res[i] = MONT->MUL_RES[i];
  }
  return true;
}

static bool mont_sq_n(const uint32_t in[kBootP256Words], unsigned count,
                      uint32_t out[kBootP256Words]) {
  u256_copy(out, in);
  for (unsigned i = 0; i < count; ++i) {
    if (!mont_mul256(out, out, out)) {
      return false;
    }
  }
  return true;
}

// Computes z^(p-2) mod p in Montgomery domain using a P-256 addition chain.
static bool p256_inv_mod_p(const uint32_t z[kBootP256Words], uint32_t out[kBootP256Words]) {
  uint32_t t2[kBootP256Words], t4[kBootP256Words], t6[kBootP256Words];
  uint32_t t8[kBootP256Words], t14[kBootP256Words], t16[kBootP256Words];
  uint32_t t30[kBootP256Words], t32[kBootP256Words], acc[kBootP256Words];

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

static bool mont_pow(const uint32_t base_mont[kBootP256Words],
                     const uint32_t exp[kBootP256Words],
                     const uint32_t one_mont[kBootP256Words],
                     uint32_t out_mont[kBootP256Words]) {
  uint32_t acc[kBootP256Words];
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

static void point_copy(JacPoint *dst, const JacPoint *src) {
  u256_copy(dst->x, src->x);
  u256_copy(dst->y, src->y);
  u256_copy(dst->z, src->z);
  dst->inf = src->inf;
}

static bool point_randomize(JacPoint *p, const uint32_t lam[kBootP256Words],
                            const uint32_t lam2[kBootP256Words],
                            const uint32_t lam3[kBootP256Words]) {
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

  uint32_t delta[kBootP256Words], gamma[kBootP256Words], beta[kBootP256Words];
  uint32_t t1[kBootP256Words], t2[kBootP256Words], alpha[kBootP256Words];
  uint32_t x3[kBootP256Words], y3[kBootP256Words], z3[kBootP256Words];
  uint32_t beta4[kBootP256Words], beta8[kBootP256Words], gamma2[kBootP256Words];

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
static bool point_add_mixed(const JacPoint *p1, const uint32_t x2[kBootP256Words],
                            const uint32_t y2[kBootP256Words], JacPoint *out) {
  if (p1->inf) {
    u256_copy(out->x, x2);
    u256_copy(out->y, y2);
    u256_copy(out->z, kP256RModP);
    out->inf = false;
    return true;
  }

  uint32_t z1z1[kBootP256Words], u2[kBootP256Words], s2[kBootP256Words];
  uint32_t h[kBootP256Words], r[kBootP256Words], hh[kBootP256Words], hhh[kBootP256Words];
  uint32_t v[kBootP256Words], x3[kBootP256Words], y3[kBootP256Words];
  uint32_t z3[kBootP256Words], t1[kBootP256Words];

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

  uint32_t z1z1[kBootP256Words], z2z2[kBootP256Words], u1[kBootP256Words], u2[kBootP256Words];
  uint32_t s1[kBootP256Words], s2[kBootP256Words], h[kBootP256Words], r[kBootP256Words];
  uint32_t hh[kBootP256Words], hhh[kBootP256Words], v[kBootP256Words];
  uint32_t x3[kBootP256Words], y3[kBootP256Words], z3[kBootP256Words], t1[kBootP256Words];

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

// Validates pub_x, pub_y lie on P-256 (y^2 == x^3 - 3x + b mod p) and returns
// them in Montgomery form mod p.
static bool validate_public_key(const uint32_t pub_x[kBootP256Words],
                                const uint32_t pub_y[kBootP256Words],
                                uint32_t qx_m[kBootP256Words],
                                uint32_t qy_m[kBootP256Words]) {
  uint32_t b_m[kBootP256Words], lhs[kBootP256Words], rhs[kBootP256Words];
  uint32_t x2[kBootP256Words], x3[kBootP256Words], three_x[kBootP256Words];

  if (!mont_set_modulus(kP256P) ||
      !mont_mul256(pub_x, kP256R2ModP, qx_m) ||
      !mont_mul256(pub_y, kP256R2ModP, qy_m) ||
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
  return u256_equal(lhs, rhs);
}

// Computes u1 = (digest * s^-1) mod n and u2 = (r * s^-1) mod n.
static bool compute_verify_scalars(const uint32_t digest[kBootP256Words],
                                   const uint32_t sig_r[kBootP256Words],
                                   const uint32_t sig_s[kBootP256Words],
                                   uint32_t u1[kBootP256Words],
                                   uint32_t u2[kBootP256Words],
                                   boot_ecdsa_progress_fn progress_cb) {
  uint32_t s_m[kBootP256Words], w_m[kBootP256Words], z_red[kBootP256Words];
  uint32_t z_m[kBootP256Words], r_m[kBootP256Words];
  uint32_t u1_m[kBootP256Words], u2_m[kBootP256Words];

  if (!mont_set_modulus(kP256N) ||
      !mont_mul256(sig_s, kP256R2ModN, s_m) ||
      !mont_pow(s_m, kP256NMinus2, kP256RModN, w_m)) {
    return false;
  }
  report_progress(progress_cb, 15u);

  u256_copy(z_red, digest);
  if (u256_gte(z_red, kP256N)) {
    mod_sub(z_red, z_red, kP256N, kP256N);
  }
  return mont_mul256(z_red, kP256R2ModN, z_m) &&
         mont_mul256(sig_r, kP256R2ModN, r_m) &&
         mont_mul256(z_m, w_m, u1_m) &&
         mont_mul256(r_m, w_m, u2_m) &&
         mont_mul256(u1_m, kOne, u1) &&
         mont_mul256(u2_m, kOne, u2);
}

// Computes R = u1*G + u2*Q in Montgomery domain mod p via Shamir's trick,
// applying Jacobian coordinate randomization from rand_lambda.
static bool shamir_mul_add(const uint32_t qx_m[kBootP256Words],
                           const uint32_t qy_m[kBootP256Words],
                           const uint32_t u1[kBootP256Words],
                           const uint32_t u2[kBootP256Words],
                           const uint32_t rand_lambda[kBootP256Words],
                           JacPoint *acc,
                           boot_ecdsa_progress_fn progress_cb) {
  uint32_t gx_m[kBootP256Words], gy_m[kBootP256Words];
  uint32_t lam[kBootP256Words], lam_m[kBootP256Words];
  uint32_t lam2_m[kBootP256Words], lam3_m[kBootP256Words];
  bool ok = false;

  if (!mont_set_modulus(kP256P) ||
      !mont_mul256(kP256Gx, kP256R2ModP, gx_m) ||
      !mont_mul256(kP256Gy, kP256R2ModP, gy_m)) {
    return false;
  }

  u256_copy(lam, rand_lambda);
  if (u256_gte(lam, kP256P)) {
    mod_sub(lam, lam, kP256P, kP256P);
  }
  if (u256_is_zero(lam)) {
    lam[0] = 1u;
  }
  if (!mont_mul256(lam, kP256R2ModP, lam_m) ||
      !mont_mul256(lam_m, lam_m, lam2_m) ||
      !mont_mul256(lam2_m, lam_m, lam3_m)) {
    goto cleanup;
  }

  JacPoint pt_g, pt_h;
  u256_copy(pt_g.x, gx_m);
  u256_copy(pt_g.y, gy_m);
  u256_copy(pt_g.z, kP256RModP);
  pt_g.inf = false;
  if (!point_add_mixed(&pt_g, qx_m, qy_m, &pt_h) ||
      !point_randomize(&pt_h, lam_m, lam2_m, lam3_m)) {
    goto cleanup;
  }

  acc->inf = true;
  bool randomized = false;
  for (int bit = 255; bit >= 0; --bit) {
    if (!point_double(acc, acc)) goto cleanup;
    const unsigned b1 = (u1[(unsigned)bit >> 5] >> ((unsigned)bit & 31u)) & 1u;
    const unsigned b2 = (u2[(unsigned)bit >> 5] >> ((unsigned)bit & 31u)) & 1u;
    const unsigned sel = (b1 << 1) | b2;
    if (sel == 1u) {
      if (!point_add_mixed(acc, qx_m, qy_m, acc)) goto cleanup;
    } else if (sel == 2u) {
      if (!point_add_mixed(acc, gx_m, gy_m, acc)) goto cleanup;
    } else if (sel == 3u) {
      if (!point_add_jac(acc, &pt_h, acc)) goto cleanup;
    }
    if (!randomized && !acc->inf) {
      if (!point_randomize(acc, lam_m, lam2_m, lam3_m)) goto cleanup;
      randomized = true;
    }
    if ((bit & 15) == 0) {
      const unsigned step = (unsigned)(255 - bit) >> 4;
      report_progress(progress_cb, 20u + step * 5u);
    }
  }
  ok = true;

cleanup:
  scrub_words(lam, kBootP256Words);
  scrub_words(lam_m, kBootP256Words);
  scrub_words(lam2_m, kBootP256Words);
  scrub_words(lam3_m, kBootP256Words);
  return ok;
}

bool boot_ecdsa_p256_verify(const uint32_t pub_x[kBootP256Words],
                            const uint32_t pub_y[kBootP256Words],
                            const uint32_t digest[kBootP256Words],
                            const uint32_t sig_r[kBootP256Words],
                            const uint32_t sig_s[kBootP256Words],
                            const uint32_t rand_lambda[kBootP256Words],
                            uint32_t jitter_seed,
                            boot_ecdsa_progress_fn progress_cb) {
  if (pub_x == NULL || pub_y == NULL || digest == NULL || sig_r == NULL || sig_s == NULL ||
      rand_lambda == NULL) {
    return false;
  }

  // 1. Validate signature range (1 <= r, s < n) and public key range (0 <= x, y < p).
  if (u256_is_zero(sig_r) || u256_gte(sig_r, kP256N) ||
      u256_is_zero(sig_s) || u256_gte(sig_s, kP256N) ||
      u256_gte(pub_x, kP256P) || u256_gte(pub_y, kP256P)) {
    return false;
  }

  // 2. Check public key lies on P-256.
  uint32_t qx_m[kBootP256Words], qy_m[kBootP256Words];
  if (!validate_public_key(pub_x, pub_y, qx_m, qy_m)) {
    return false;
  }
  report_progress(progress_cb, 5u);

  // 3. Compute verification scalars u1, u2 mod n.
  uint32_t u1[kBootP256Words], u2[kBootP256Words];
  if (!compute_verify_scalars(digest, sig_r, sig_s, u1, u2, progress_cb)) {
    return false;
  }

  // 4. Compute R = u1*G + u2*Q in randomized Jacobian coordinates.
  JacPoint acc;
  if (!shamir_mul_add(qx_m, qy_m, u1, u2, rand_lambda, &acc, progress_cb) ||
      acc.inf || u256_is_zero(acc.z)) {
    return false;
  }

  // 5. Recover affine x = X / Z^2 (mod p) and reduce mod n.
  uint32_t z_inv[kBootP256Words], z_inv2[kBootP256Words];
  uint32_t rx_m[kBootP256Words], rx[kBootP256Words];
  if (!p256_inv_mod_p(acc.z, z_inv) ||
      !mont_mul256(z_inv, z_inv, z_inv2) ||
      !mont_mul256(acc.x, z_inv2, rx_m) ||
      !mont_mul256(rx_m, kOne, rx)) {
    return false;
  }
  if (u256_gte(rx, kP256N)) {
    mod_sub(rx, rx, kP256N, kP256N);
  }
  report_progress(progress_cb, 100u);

  random_jitter(jitter_seed);
  return u256_equal(rx, sig_r);
}
