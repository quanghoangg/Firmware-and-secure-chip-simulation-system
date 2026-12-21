#ifndef CCCD_BOOT_ECDSA_P256_H_
#define CCCD_BOOT_ECDSA_P256_H_

#include <stdbool.h>
#include <stdint.h>

enum {
  kBootP256Words = 8u,
};

typedef void (*boot_ecdsa_progress_fn)(unsigned pct);

// Verifies an ECDSA-P256 signature (sig_r, sig_s) over a 256-bit SHA-256 digest
// against affine public key (pub_x, pub_y), all in little-endian 32-bit word order.
// rand_lambda supplies 256 bits of entropy for Jacobian coordinate randomization,
// jitter_seed adds randomized delay before final comparison, and progress_cb is optional.
bool boot_ecdsa_p256_verify(const uint32_t pub_x[kBootP256Words],
                            const uint32_t pub_y[kBootP256Words],
                            const uint32_t digest[kBootP256Words],
                            const uint32_t sig_r[kBootP256Words],
                            const uint32_t sig_s[kBootP256Words],
                            const uint32_t rand_lambda[kBootP256Words],
                            uint32_t jitter_seed,
                            boot_ecdsa_progress_fn progress_cb);

#endif /* CCCD_BOOT_ECDSA_P256_H_ */
