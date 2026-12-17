#ifndef CCCD_TYPES_H_
#define CCCD_TYPES_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CMSIS-style MMIO register access qualifiers. */
#ifndef __I
#define __I volatile const
#endif
#ifndef __O
#define __O volatile
#endif
#ifndef __IO
#define __IO volatile
#endif

/* Single-bit and bit-field manipulation helpers. */
#define CCCD_BIT(n) (UINT32_C(1) << (n))

#define CCCD_FIELD_GET(val, mask, shift) \
  (((uint32_t)(val) >> (shift)) & (uint32_t)(mask))

#define CCCD_FIELD_PREP(mask, shift, data) \
  (((uint32_t)(data) & (uint32_t)(mask)) << (shift))

#define CCCD_FIELD_SET(val, mask, shift, data) \
  (((uint32_t)(val) & ~((uint32_t)(mask) << (shift))) | \
   CCCD_FIELD_PREP((mask), (shift), (data)))

/* 4-bit multi-bit boolean encodings used by hardware control registers. */
#define CCCD_MUBI4_TRUE  (0x6u)
#define CCCD_MUBI4_FALSE (0x9u)
#define CCCD_MUBI4_MASK  (0xFu)

/* Shadowed register write: commit requires two identical consecutive writes. */
static inline void cccd_write_shadowed(__IO uint32_t *reg, uint32_t val) {
  *reg = val;
  *reg = val;
}

#ifdef __cplusplus
}
#endif

#endif /* CCCD_TYPES_H_ */
