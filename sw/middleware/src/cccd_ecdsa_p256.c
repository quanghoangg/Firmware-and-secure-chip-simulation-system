#include "cccd_ecdsa_p256.h"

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

static HAL_StatusTypeDef mont_sq_n(const MONT_HandleTypeDef *mont,
                                   const uint32_t in[8], unsigned count,
                                   uint32_t out[8]) {
  u256_copy(out, in);
  for (unsigned i = 0; i < count; ++i) {
    HAL_StatusTypeDef s = HAL_MONT_Mul256Exec(mont, out, out, out, NULL);
    if (s != HAL_OK) {
      return s;
    }
  }
  return HAL_OK;
}

// Computes z^(p-2) mod p in Montgomery domain using a P-256 addition chain.
static HAL_StatusTypeDef p256_inv_mod_p(const MONT_HandleTypeDef *mont,
                                        const uint32_t z[8], uint32_t out[8]) {
  uint32_t t2[8], t4[8], t6[8], t8[8], t14[8], t16[8], t30[8], t32[8], acc[8];
  HAL_StatusTypeDef s;

  if ((s = mont_sq_n(mont, z, 1, t2)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t2, z, t2, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t2, 2, t4)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t4, t2, t4, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t4, 4, t8)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t8, t4, t8, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t8, 8, t16)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t16, t8, t16, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t16, 16, t32)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t32, t16, t32, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t32, 32, acc)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, acc, z, acc, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, acc, 128, acc)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, acc, t32, acc, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, acc, 32, acc)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, acc, t32, acc, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t4, 2, t6)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t6, t2, t6, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t8, 6, t14)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t14, t6, t14, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, t16, 14, t30)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t30, t14, t30, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, acc, 30, acc)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, acc, t30, acc, NULL)) != HAL_OK) return s;

  if ((s = mont_sq_n(mont, acc, 2, acc)) != HAL_OK) return s;
  return HAL_MONT_Mul256Exec(mont, acc, z, out, NULL);
}

static HAL_StatusTypeDef mont_pow(const MONT_HandleTypeDef *mont,
                                  const uint32_t base_mont[8],
                                  const uint32_t exp[8],
                                  const uint32_t one_mont[8],
                                  uint32_t out_mont[8]) {
  uint32_t acc[8];
  u256_copy(acc, one_mont);
  for (int bit = 255; bit >= 0; --bit) {
    HAL_StatusTypeDef status = HAL_MONT_Mul256Exec(mont, acc, acc, acc, NULL);
    if (status != HAL_OK) {
      return status;
    }
    if (((exp[bit >> 5] >> (bit & 31)) & 1u) != 0) {
      status = HAL_MONT_Mul256Exec(mont, acc, base_mont, acc, NULL);
      if (status != HAL_OK) {
        return status;
      }
    }
  }
  u256_copy(out_mont, acc);
  return HAL_OK;
}

typedef struct {
  uint32_t x[8];
  uint32_t y[8];
  uint32_t z[8];
  bool inf;
} JacPoint;

// Jacobian doubling for a = -3 (EFD dbl-2001-b): 8 MontMul calls.
static HAL_StatusTypeDef point_double(const MONT_HandleTypeDef *mont,
                                      const JacPoint *p, JacPoint *out) {
  if (p->inf || u256_is_zero(p->y) || u256_is_zero(p->z)) {
    out->inf = true;
    return HAL_OK;
  }

  uint32_t delta[8], gamma[8], beta[8], t1[8], t2[8], alpha[8];
  uint32_t x3[8], y3[8], z3[8], beta4[8], beta8[8], gamma2[8];
  HAL_StatusTypeDef s;

  if ((s = HAL_MONT_Mul256Exec(mont, p->z, p->z, delta, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p->y, p->y, gamma, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p->x, gamma, beta, NULL)) != HAL_OK) return s;

  mod_sub(t1, p->x, delta, kP256P);
  mod_add(t2, p->x, delta, kP256P);
  if ((s = HAL_MONT_Mul256Exec(mont, t1, t2, alpha, NULL)) != HAL_OK) return s;
  mod_add(t1, alpha, alpha, kP256P);
  mod_add(alpha, t1, alpha, kP256P);  // alpha = 3 * (X - Z^2) * (X + Z^2)

  // X3 = alpha^2 - 8*beta
  if ((s = HAL_MONT_Mul256Exec(mont, alpha, alpha, x3, NULL)) != HAL_OK) return s;
  mod_add(t1, beta, beta, kP256P);      // 2*beta
  mod_add(beta4, t1, t1, kP256P);       // 4*beta
  mod_add(beta8, beta4, beta4, kP256P); // 8*beta
  mod_sub(x3, x3, beta8, kP256P);

  // Z3 = 2 * Y * Z
  if ((s = HAL_MONT_Mul256Exec(mont, p->y, p->z, z3, NULL)) != HAL_OK) return s;
  mod_add(z3, z3, z3, kP256P);

  // Y3 = alpha * (4*beta - X3) - 8*gamma^2
  mod_sub(t1, beta4, x3, kP256P);
  if ((s = HAL_MONT_Mul256Exec(mont, alpha, t1, y3, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, gamma, gamma, gamma2, NULL)) != HAL_OK) return s;
  mod_add(t1, gamma2, gamma2, kP256P);
  mod_add(t1, t1, t1, kP256P);
  mod_add(t1, t1, t1, kP256P);  // 8*gamma^2
  mod_sub(y3, y3, t1, kP256P);

  u256_copy(out->x, x3);
  u256_copy(out->y, y3);
  u256_copy(out->z, z3);
  out->inf = false;
  return HAL_OK;
}

// Mixed Jacobian + affine addition (p2 has z == R mod p): 11 MontMul calls.
static HAL_StatusTypeDef point_add_mixed(const MONT_HandleTypeDef *mont,
                                         const JacPoint *p1,
                                         const uint32_t x2[8], const uint32_t y2[8],
                                         JacPoint *out) {
  if (p1->inf) {
    u256_copy(out->x, x2);
    u256_copy(out->y, y2);
    u256_copy(out->z, kP256RModP);
    out->inf = false;
    return HAL_OK;
  }

  uint32_t z1z1[8], u2[8], s2[8], h[8], r[8];
  uint32_t hh[8], hhh[8], v[8], x3[8], y3[8], z3[8], t1[8];
  HAL_StatusTypeDef s;

  if ((s = HAL_MONT_Mul256Exec(mont, p1->z, p1->z, z1z1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, x2, z1z1, u2, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p1->z, z1z1, t1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, y2, t1, s2, NULL)) != HAL_OK) return s;

  mod_sub(h, u2, p1->x, kP256P);
  mod_sub(r, s2, p1->y, kP256P);
  if (u256_is_zero(h)) {
    if (u256_is_zero(r)) {
      return point_double(mont, p1, out);
    }
    out->inf = true;
    return HAL_OK;
  }

  if ((s = HAL_MONT_Mul256Exec(mont, h, h, hh, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, h, hh, hhh, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p1->x, hh, v, NULL)) != HAL_OK) return s;

  if ((s = HAL_MONT_Mul256Exec(mont, r, r, x3, NULL)) != HAL_OK) return s;
  mod_sub(x3, x3, hhh, kP256P);
  mod_add(t1, v, v, kP256P);
  mod_sub(x3, x3, t1, kP256P);

  mod_sub(t1, v, x3, kP256P);
  if ((s = HAL_MONT_Mul256Exec(mont, r, t1, y3, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p1->y, hhh, t1, NULL)) != HAL_OK) return s;
  mod_sub(y3, y3, t1, kP256P);

  if ((s = HAL_MONT_Mul256Exec(mont, p1->z, h, z3, NULL)) != HAL_OK) return s;

  u256_copy(out->x, x3);
  u256_copy(out->y, y3);
  u256_copy(out->z, z3);
  out->inf = false;
  return HAL_OK;
}

static void point_copy(JacPoint *dst, const JacPoint *src) {
  u256_copy(dst->x, src->x);
  u256_copy(dst->y, src->y);
  u256_copy(dst->z, src->z);
  dst->inf = src->inf;
}

// General Jacobian addition: 16 MontMul calls.
static HAL_StatusTypeDef point_add_jac(const MONT_HandleTypeDef *mont,
                                       const JacPoint *p1, const JacPoint *p2,
                                       JacPoint *out) {
  if (p1->inf) {
    point_copy(out, p2);
    return HAL_OK;
  }
  if (p2->inf) {
    point_copy(out, p1);
    return HAL_OK;
  }

  uint32_t z1z1[8], z2z2[8], u1[8], u2[8], s1[8], s2[8];
  uint32_t h[8], r[8], hh[8], hhh[8], v[8], x3[8], y3[8], z3[8], t1[8];
  HAL_StatusTypeDef s;

  if ((s = HAL_MONT_Mul256Exec(mont, p1->z, p1->z, z1z1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p2->z, p2->z, z2z2, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p1->x, z2z2, u1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p2->x, z1z1, u2, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p2->z, z2z2, t1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p1->y, t1, s1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p1->z, z1z1, t1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, p2->y, t1, s2, NULL)) != HAL_OK) return s;

  mod_sub(h, u2, u1, kP256P);
  mod_sub(r, s2, s1, kP256P);
  if (u256_is_zero(h)) {
    if (u256_is_zero(r)) {
      return point_double(mont, p1, out);
    }
    out->inf = true;
    return HAL_OK;
  }

  if ((s = HAL_MONT_Mul256Exec(mont, h, h, hh, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, h, hh, hhh, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, u1, hh, v, NULL)) != HAL_OK) return s;

  if ((s = HAL_MONT_Mul256Exec(mont, r, r, x3, NULL)) != HAL_OK) return s;
  mod_sub(x3, x3, hhh, kP256P);
  mod_add(t1, v, v, kP256P);
  mod_sub(x3, x3, t1, kP256P);

  mod_sub(t1, v, x3, kP256P);
  if ((s = HAL_MONT_Mul256Exec(mont, r, t1, y3, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, s1, hhh, t1, NULL)) != HAL_OK) return s;
  mod_sub(y3, y3, t1, kP256P);

  if ((s = HAL_MONT_Mul256Exec(mont, p1->z, p2->z, t1, NULL)) != HAL_OK) return s;
  if ((s = HAL_MONT_Mul256Exec(mont, t1, h, z3, NULL)) != HAL_OK) return s;

  u256_copy(out->x, x3);
  u256_copy(out->y, y3);
  u256_copy(out->z, z3);
  out->inf = false;
  return HAL_OK;
}

HAL_StatusTypeDef CCCD_ECDSA_P256_Verify(const MONT_HandleTypeDef *mont,
                                         const uint32_t digest[8],
                                         const uint32_t sig_r[8],
                                         const uint32_t sig_s[8],
                                         const uint32_t pub_x[8],
                                         const uint32_t pub_y[8],
                                         bool *valid_out) {
  if (mont == NULL || digest == NULL || sig_r == NULL || sig_s == NULL ||
      pub_x == NULL || pub_y == NULL || valid_out == NULL) {
    return HAL_ERROR;
  }
  *valid_out = false;

  // 1. Validate signature range: 1 <= r < n, 1 <= s < n.
  if (u256_is_zero(sig_r) || u256_gte(sig_r, kP256N) ||
      u256_is_zero(sig_s) || u256_gte(sig_s, kP256N)) {
    return HAL_OK;
  }
  // Validate public key coordinates: 0 <= pub_x < p, 0 <= pub_y < p.
  if (u256_gte(pub_x, kP256P) || u256_gte(pub_y, kP256P)) {
    return HAL_OK;
  }

  HAL_StatusTypeDef status;
  // 2. Check public key is on P-256: y^2 == x^3 - 3*x + b (mod p).
  uint32_t qx_m[8], qy_m[8], b_m[8], lhs[8], rhs[8], x2[8], x3[8], three_x[8];
  if ((status = HAL_MONT_Mul256SetModulus(mont, kP256P)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, pub_x, kP256R2ModP, qx_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, pub_y, kP256R2ModP, qy_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, kP256B, kP256R2ModP, b_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, qy_m, qy_m, lhs, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, qx_m, qx_m, x2, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, x2, qx_m, x3, NULL)) != HAL_OK) return status;
  mod_add(three_x, qx_m, qx_m, kP256P);
  mod_add(three_x, three_x, qx_m, kP256P);
  mod_sub(rhs, x3, three_x, kP256P);
  mod_add(rhs, rhs, b_m, kP256P);
  if (!u256_equal(lhs, rhs)) {
    return HAL_OK;
  }

  // 3. Compute scalars mod n: w = s^(-1), u1 = digest*w, u2 = r*w (mod n).
  uint32_t s_m[8], w_m[8], z_red[8], z_m[8], r_m[8], u1_m[8], u2_m[8];
  uint32_t u1[8], u2[8];
  if ((status = HAL_MONT_Mul256SetModulus(mont, kP256N)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, sig_s, kP256R2ModN, s_m, NULL)) != HAL_OK) return status;
  if ((status = mont_pow(mont, s_m, kP256NMinus2, kP256RModN, w_m)) != HAL_OK) return status;

  u256_copy(z_red, digest);
  if (u256_gte(z_red, kP256N)) {
    mod_sub(z_red, z_red, kP256N, kP256N);
  }
  if ((status = HAL_MONT_Mul256Exec(mont, z_red, kP256R2ModN, z_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, sig_r, kP256R2ModN, r_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, z_m, w_m, u1_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, r_m, w_m, u2_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, u1_m, kOne, u1, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, u2_m, kOne, u2, NULL)) != HAL_OK) return status;

  // 4. Compute R = u1*G + u2*Q in Montgomery domain mod p via Shamir's trick.
  uint32_t gx_m[8], gy_m[8];
  if ((status = HAL_MONT_Mul256SetModulus(mont, kP256P)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, kP256Gx, kP256R2ModP, gx_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, kP256Gy, kP256R2ModP, gy_m, NULL)) != HAL_OK) return status;

  JacPoint pt_g, pt_h, acc;
  u256_copy(pt_g.x, gx_m);
  u256_copy(pt_g.y, gy_m);
  u256_copy(pt_g.z, kP256RModP);
  pt_g.inf = false;
  if ((status = point_add_mixed(mont, &pt_g, qx_m, qy_m, &pt_h)) != HAL_OK) return status;

  acc.inf = true;
  for (int bit = 255; bit >= 0; --bit) {
    if ((status = point_double(mont, &acc, &acc)) != HAL_OK) return status;
    const unsigned b1 = (u1[bit >> 5] >> (bit & 31)) & 1u;
    const unsigned b2 = (u2[bit >> 5] >> (bit & 31)) & 1u;
    const unsigned sel = (b1 << 1) | b2;
    if (sel == 1u) {
      if ((status = point_add_mixed(mont, &acc, qx_m, qy_m, &acc)) != HAL_OK) return status;
    } else if (sel == 2u) {
      if ((status = point_add_mixed(mont, &acc, gx_m, gy_m, &acc)) != HAL_OK) return status;
    } else if (sel == 3u) {
      if ((status = point_add_jac(mont, &acc, &pt_h, &acc)) != HAL_OK) return status;
    }
  }

  if (acc.inf || u256_is_zero(acc.z)) {
    return HAL_OK;
  }

  // 5. Recover affine x = X / Z^2 (mod p) and reduce mod n.
  uint32_t z_inv[8], z_inv2[8], rx_m[8], rx[8];
  if ((status = p256_inv_mod_p(mont, acc.z, z_inv)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, z_inv, z_inv, z_inv2, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, acc.x, z_inv2, rx_m, NULL)) != HAL_OK) return status;
  if ((status = HAL_MONT_Mul256Exec(mont, rx_m, kOne, rx, NULL)) != HAL_OK) return status;

  if (u256_gte(rx, kP256N)) {
    mod_sub(rx, rx, kP256N, kP256N);
  }
  *valid_out = u256_equal(rx, sig_r);
  return HAL_OK;
}
