#ifndef CCCD_EXAMPLE_MONTGOMERY_VECTORS_H_
#define CCCD_EXAMPLE_MONTGOMERY_VECTORS_H_

#include <stddef.h>
#include <stdint.h>

typedef struct {
  const char *name;
  const uint32_t *base;
  const uint32_t *exponent;
  size_t exponent_words;
  const uint32_t *modulus;
  const uint32_t *expected;
  size_t modulus_words;
} ModExpVector;

typedef struct {
  const char *name;
  const uint32_t *a;
  const uint32_t *b;
  const uint32_t *mod;
  const uint32_t *expected;
} Mul256Vector;

/* Big-endian modular exponentiation vectors (32-bit, 64-bit, 128-bit). */
static const uint32_t kModExpM1[] = {0x00000003u};
static const uint32_t kModExpE1[] = {0x00000007u};
static const uint32_t kModExpN1[] = {0x0000000bu};
static const uint32_t kModExpC1[] = {0x00000009u};

static const uint32_t kModExpM2[] = {0x00000001u, 0x946473e1u};
static const uint32_t kModExpE2[] = {0x00000001u, 0x0e85e74fu};
static const uint32_t kModExpN2[] = {0x00000001u, 0x70754797u};
static const uint32_t kModExpC2[] = {0x00000000u, 0x7761ed4fu};

static const uint32_t kModExpM3[] = {0xb6684dc3u, 0x79a5824bu};
static const uint32_t kModExpE3[] = {0x00010001u};
static const uint32_t kModExpN3[] = {0xf077656fu, 0x3bf9e69bu};
static const uint32_t kModExpC3[] = {0x132d8e17u, 0xdd4d85a4u};

static const ModExpVector kModExpVectors[] = {
    {"32-bit modexp", kModExpM1, kModExpE1, 1, kModExpN1, kModExpC1, 1},
    {"64-bit modexp", kModExpM2, kModExpE2, 2, kModExpN2, kModExpC2, 2},
    {"64-bit modexp (e=65537)", kModExpM3, kModExpE3, 1, kModExpN3, kModExpC3, 2},
};

static const uint32_t kModExp128M[] = {
    0x29462882u, 0x12caa2d5u, 0xb80e1c66u, 0x1006807fu,
};
static const uint32_t kModExp128E[] = {
    0x3285c343u, 0x2acbcb0fu, 0x4d023228u, 0x2ecc73dbu,
};
static const uint32_t kModExp128N[] = {
    0xd40c4727u, 0x2441b25fu, 0x13792821u, 0xc074a5d3u,
};
static const uint32_t kModExp128C[] = {
    0xaf3756cfu, 0xaab8577du, 0x0a86ff14u, 0xd8c16995u,
};
static const ModExpVector kModExp128Vector = {
    "128-bit modexp", kModExp128M, kModExp128E, 4, kModExp128N, kModExp128C, 4,
};

/* Little-endian 256-bit CIOS Montgomery multiplication vectors (NIST P-256). */
static const uint32_t kMul256P256P[8] = {
    0xffffffffu, 0xffffffffu, 0xffffffffu, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000001u, 0xffffffffu,
};
static const uint32_t kMul256P256N[8] = {
    0xfc632551u, 0xf3b9cac2u, 0xa7179e84u, 0xbce6faadu,
    0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu,
};
static const uint32_t kMul256Gx[8] = {
    0xd898c296u, 0xf4a13945u, 0x2deb33a0u, 0x77037d81u,
    0x63a440f2u, 0xf8bce6e5u, 0xe12c4247u, 0x6b17d1f2u,
};
static const uint32_t kMul256Gy[8] = {
    0x37bf51f5u, 0xcbb64068u, 0x6b315eceu, 0x2bce3357u,
    0x7c0f9e16u, 0x8ee7eb4au, 0xfe1a7f9bu, 0x4fe342e2u,
};
static const uint32_t kMul256PMinus1[8] = {
    0xfffffffeu, 0xffffffffu, 0xffffffffu, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000001u, 0xffffffffu,
};
static const uint32_t kMul256ExpGxGyModP[8] = {
    0xc45209acu, 0x31bac195u, 0x096cda3du, 0x7dfafdb3u,
    0x834c5e4au, 0x8bd273e2u, 0x6e2462a5u, 0xc6d07b44u,
};
static const uint32_t kMul256ExpPMinus1SqModP[8] = {
    0x00000000u, 0x00000003u, 0xfffffffeu, 0x00000001u,
    0x00000002u, 0xfffffffdu, 0x00000003u, 0xfffffffeu,
};
static const uint32_t kMul256ExpGxGyModN[8] = {
    0xf2508da1u, 0x9bb7aaddu, 0xc265eeb4u, 0xec817f5fu,
    0x001471ddu, 0xf9df5ea0u, 0x30806259u, 0x2c0541c9u,
};

static const Mul256Vector kMul256Vectors[] = {
    {"Gx * Gy * R^-1 mod p", kMul256Gx, kMul256Gy, kMul256P256P, kMul256ExpGxGyModP},
    {"(p-1)^2 * R^-1 mod p", kMul256PMinus1, kMul256PMinus1, kMul256P256P,
     kMul256ExpPMinus1SqModP},
    {"Gx * Gy * R^-1 mod n", kMul256Gx, kMul256Gy, kMul256P256N, kMul256ExpGxGyModN},
};

#endif /* CCCD_EXAMPLE_MONTGOMERY_VECTORS_H_ */
