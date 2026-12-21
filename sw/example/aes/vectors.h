#ifndef CCCD_EXAMPLE_AES_VECTORS_H_
#define CCCD_EXAMPLE_AES_VECTORS_H_

#include <stdint.h>

#include "cccd_hal_aes.h"

/* Public AES-128 ECB demo key (second key share is all-zero). */
static const uint8_t kDemoKey[HAL_AES_BLOCK_BYTES] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
};

#endif /* CCCD_EXAMPLE_AES_VECTORS_H_ */
