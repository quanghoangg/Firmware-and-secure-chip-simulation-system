#ifndef CCCD_H_
#define CCCD_H_

#include "cccd_types.h"
#include "cccd_memmap.h"

#include "regs/cccd_uart_regs.h"
#include "regs/cccd_flash_ctrl_regs.h"
#include "regs/cccd_hmac_regs.h"
#include "regs/cccd_entropy_src_regs.h"
#include "regs/cccd_csrng_regs.h"
#include "regs/cccd_mont_regs.h"

#define UART0       ((CCCD_UART_TypeDef *)(uintptr_t)CCCD_UART0_BASE)
#define FLASH_CTRL  ((CCCD_FLASH_CTRL_TypeDef *)(uintptr_t)CCCD_FLASH_CTRL_BASE)
#define HMAC        ((CCCD_HMAC_TypeDef *)(uintptr_t)CCCD_HMAC_BASE)
#define ENTROPY_SRC ((CCCD_ENTROPY_SRC_TypeDef *)(uintptr_t)CCCD_ENTROPY_SRC_BASE)
#define CSRNG       ((CCCD_CSRNG_TypeDef *)(uintptr_t)CCCD_CSRNG_BASE)
#define MONT        ((CCCD_MONT_TypeDef *)(uintptr_t)CCCD_MONT_BASE)

#endif /* CCCD_H_ */
