#ifndef CCCD_MONT_REGS_H_
#define CCCD_MONT_REGS_H_

#include "cccd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware parameters */
#define MONT_MUL256_WORDS (8u)

typedef struct {
  /* secworks/modexp engine (0x000..0x1FF) */
  __I  uint32_t NAME0;            /* 0x000: Core name word 0 */
  __I  uint32_t NAME1;            /* 0x004: Core name word 1 */
  __I  uint32_t VERSION;          /* 0x008: Core version */
  uint32_t      RESERVED0[5];     /* 0x00C..0x01C */
  __IO uint32_t CTRL;             /* 0x020: ModExp control */
  __I  uint32_t STATUS;           /* 0x024: ModExp status */
  uint32_t      RESERVED1[6];     /* 0x028..0x03C */
  __I  uint32_t CYCLES_HIGH;      /* 0x040: ModExp cycle counter [63:32] */
  __I  uint32_t CYCLES_LOW;       /* 0x044: ModExp cycle counter [31:0] */
  uint32_t      RESERVED2[14];    /* 0x048..0x07C */
  __IO uint32_t MODULUS_LENGTH;   /* 0x080: Modulus length in 32-bit words */
  __IO uint32_t EXPONENT_LENGTH;  /* 0x084: Exponent length in 32-bit words */
  uint32_t      RESERVED3[14];    /* 0x088..0x0BC */
  __O  uint32_t MODULUS_PTR_RST;  /* 0x0C0: Reset modulus memory pointer */
  __IO uint32_t MODULUS_DATA;     /* 0x0C4: Modulus memory data port */
  uint32_t      RESERVED4[14];    /* 0x0C8..0x0FC */
  __O  uint32_t EXPONENT_PTR_RST; /* 0x100: Reset exponent memory pointer */
  __IO uint32_t EXPONENT_DATA;    /* 0x104: Exponent memory data port */
  uint32_t      RESERVED5[14];    /* 0x108..0x13C */
  __O  uint32_t MESSAGE_PTR_RST;  /* 0x140: Reset message/base memory pointer */
  __IO uint32_t MESSAGE_DATA;     /* 0x144: Message/base memory data port */
  uint32_t      RESERVED6[14];    /* 0x148..0x17C */
  __O  uint32_t RESULT_PTR_RST;   /* 0x180: Reset result memory pointer */
  __I  uint32_t RESULT_DATA;      /* 0x184: Result memory data port */
  uint32_t      RESERVED7[30];    /* 0x188..0x1FC */

  /* 256-bit CIOS Montgomery multiplier (0x200..0x29F) */
  __O  uint32_t MUL_CTRL;         /* 0x200: CIOS multiplier control */
  __I  uint32_t MUL_STATUS;       /* 0x204: CIOS multiplier status */
  __IO uint32_t MUL_N0_PRIME;     /* 0x208: -N[0]^(-1) mod 2^32 */
  __I  uint32_t MUL_CYCLES;       /* 0x20C: CIOS multiplier cycle count */
  uint32_t      RESERVED8[4];     /* 0x210..0x21C */
  __IO uint32_t MUL_A[8];         /* 0x220..0x23C: Operand A (256-bit LE limbs) */
  __IO uint32_t MUL_B[8];         /* 0x240..0x25C: Operand B (256-bit LE limbs) */
  __IO uint32_t MUL_N[8];         /* 0x260..0x27C: Modulus N (256-bit LE limbs) */
  __I  uint32_t MUL_RES[8];       /* 0x280..0x29C: Result A*B*R^-1 mod N */
} MONT_TypeDef;

_Static_assert(__builtin_offsetof(MONT_TypeDef, NAME0)            == 0x000u, "MONT NAME0 offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, NAME1)            == 0x004u, "MONT NAME1 offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, VERSION)          == 0x008u, "MONT VERSION offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, CTRL)             == 0x020u, "MONT CTRL offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, STATUS)           == 0x024u, "MONT STATUS offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, CYCLES_HIGH)      == 0x040u, "MONT CYCLES_HIGH offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, CYCLES_LOW)       == 0x044u, "MONT CYCLES_LOW offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MODULUS_LENGTH)   == 0x080u, "MONT MODULUS_LENGTH offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, EXPONENT_LENGTH)  == 0x084u, "MONT EXPONENT_LENGTH offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MODULUS_PTR_RST)  == 0x0C0u, "MONT MODULUS_PTR_RST offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MODULUS_DATA)     == 0x0C4u, "MONT MODULUS_DATA offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, EXPONENT_PTR_RST) == 0x100u, "MONT EXPONENT_PTR_RST offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, EXPONENT_DATA)    == 0x104u, "MONT EXPONENT_DATA offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MESSAGE_PTR_RST)  == 0x140u, "MONT MESSAGE_PTR_RST offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MESSAGE_DATA)     == 0x144u, "MONT MESSAGE_DATA offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, RESULT_PTR_RST)   == 0x180u, "MONT RESULT_PTR_RST offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, RESULT_DATA)      == 0x184u, "MONT RESULT_DATA offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_CTRL)         == 0x200u, "MONT MUL_CTRL offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_STATUS)       == 0x204u, "MONT MUL_STATUS offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_N0_PRIME)     == 0x208u, "MONT MUL_N0_PRIME offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_CYCLES)       == 0x20Cu, "MONT MUL_CYCLES offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_A)            == 0x220u, "MONT MUL_A offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_B)            == 0x240u, "MONT MUL_B offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_N)            == 0x260u, "MONT MUL_N offset");
_Static_assert(__builtin_offsetof(MONT_TypeDef, MUL_RES)          == 0x280u, "MONT MUL_RES offset");

/* CTRL / MUL_CTRL register */
#define MONT_CTRL_START_BIT     (0u)
#define MONT_MUL_CTRL_START_BIT (0u)

/* STATUS / MUL_STATUS register */
#define MONT_STATUS_READY_BIT     (0u)
#define MONT_MUL_STATUS_READY_BIT (0u)
#define MONT_MUL_STATUS_DONE_BIT  (1u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_MONT_REGS_H_ */
