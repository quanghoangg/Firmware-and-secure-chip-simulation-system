#ifndef CCCD_H_
#define CCCD_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cccd_types.h"
#include "cccd_memmap.h"

#include "regs/cccd_uart_regs.h"
#include "regs/cccd_aes_regs.h"
#include "regs/cccd_hmac_regs.h"
#include "regs/cccd_kmac_regs.h"
#include "regs/cccd_entropy_src_regs.h"
#include "regs/cccd_csrng_regs.h"
#include "regs/cccd_edn_regs.h"
#include "regs/cccd_flash_ctrl_regs.h"
#include "regs/cccd_otbn_regs.h"
#include "regs/cccd_iso7816_regs.h"
#include "regs/cccd_iso14443_regs.h"
#include "regs/cccd_mont_regs.h"
#include "regs/cccd_boot_ctrl_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* STM32 CMSIS-style peripheral register block pointers */
#define UART0       ((UART_TypeDef *)CCCD_UART0_BASE)
#define UART1       ((UART_TypeDef *)CCCD_UART1_BASE)
#define AES         ((AES_TypeDef *)CCCD_AES_BASE)
#define HMAC        ((HMAC_TypeDef *)CCCD_HMAC_BASE)
#define KMAC        ((KMAC_TypeDef *)CCCD_KMAC_BASE)
#define ENTROPY_SRC ((ENTROPY_SRC_TypeDef *)CCCD_ENTROPY_SRC_BASE)
#define CSRNG       ((CSRNG_TypeDef *)CCCD_CSRNG_BASE)
#define EDN         ((EDN_TypeDef *)CCCD_EDN_BASE)
#define FLASH_CTRL  ((FLASH_CTRL_TypeDef *)CCCD_FLASH_CTRL_BASE)
#define OTBN        ((OTBN_TypeDef *)CCCD_OTBN_BASE)
#define ISO7816     ((ISO7816_TypeDef *)CCCD_ISO7816_BASE)
#define ISO14443    ((ISO14443_TypeDef *)CCCD_ISO14443_BASE)
#define MONT        ((MONT_TypeDef *)CCCD_MONT_BASE)
#define BOOT_CTRL   ((BOOT_CTRL_TypeDef *)CCCD_BOOT_CTRL_BASE)

extern uint32_t SystemCoreClock;
void SystemInit(void);

#ifdef __cplusplus
}
#endif

#endif /* CCCD_H_ */
