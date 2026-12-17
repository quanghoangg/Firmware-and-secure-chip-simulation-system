#ifndef CCCD_ECDSA_P256_H_
#define CCCD_ECDSA_P256_H_

#include <stdbool.h>
#include <stdint.h>

#include "cccd_hal_mont.h"

// Verifies an ECDSA-P256 signature using the 256-bit Montgomery multiplier in
// cccd_mont. All 256-bit inputs (digest, signature r/s, public key x/y) use
// little-endian 32-bit word order (index 0 = LSW), matching the CCCD signed
// manifest format and sw/example/otbn/p256_vector.h.
// Sets *valid_out to true iff the public key is on P-256 and the signature is
// valid. Returns HAL_OK if the hardware completed without bus/timeout error.
HAL_StatusTypeDef CCCD_ECDSA_P256_Verify(const MONT_HandleTypeDef *mont,
                                         const uint32_t digest[8],
                                         const uint32_t sig_r[8],
                                         const uint32_t sig_s[8],
                                         const uint32_t pub_x[8],
                                         const uint32_t pub_y[8],
                                         bool *valid_out);

#endif
