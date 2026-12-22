#ifndef CCCD_SECURE_BOOT_H_
#define CCCD_SECURE_BOOT_H_

#include "boot_util.h"

/* Verifies the flash image (Cold Boot ECDSA-P256 or Fast Boot SHA-256), locks
 * flash read-only and PMP regions, and scrubs sensitive intermediates. */
hardened_bool_t secure_boot_verify(void);

#endif /* CCCD_SECURE_BOOT_H_ */
