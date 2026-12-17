#ifndef CCCD_TYPES_H_
#define CCCD_TYPES_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define __I  volatile const
#define __O  volatile
#define __IO volatile

#define CCCD_BIT(bit) (UINT32_C(1) << (bit))

#define CCCD_FIELD_PREP(mask, pos, val) \
  (((uint32_t)(val) & (uint32_t)(mask)) << (pos))

#define CCCD_FIELD_GET(reg, mask, pos) \
  (((uint32_t)(reg) >> (pos)) & (uint32_t)(mask))

#define CCCD_FIELD_SET(reg, mask, pos, val) \
  (((uint32_t)(reg) & ~((uint32_t)(mask) << (pos))) | CCCD_FIELD_PREP((mask), (pos), (val)))

/* Multi-bit boolean (MuBi4) encodings. */
#define CCCD_MUBI4_TRUE  (0x6u)
#define CCCD_MUBI4_FALSE (0x9u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_TYPES_H_ */
