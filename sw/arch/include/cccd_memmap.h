#ifndef CCCD_MEMMAP_H_
#define CCCD_MEMMAP_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Memory regions */
#define CCCD_ROM_BASE          ((uintptr_t)0x00040000u)
#define CCCD_ROM_SIZE          (0x00004000u)

#define CCCD_SRAM_BASE         ((uintptr_t)0x10000000u)
#define CCCD_SRAM_SIZE         (0x00004000u)

#define CCCD_ENTRY_OFFSET      (0x00000080u)

#define CCCD_FLASH_BASE        ((uintptr_t)0x20000000u)
#define CCCD_FLASH_SIZE        (0x00010000u)
#define CCCD_FLASH_BANK_SIZE   (0x00008000u)
#define CCCD_FLASH_PAGE_SIZE   (0x00000800u)
#define CCCD_FLASH_ENTRY       (CCCD_FLASH_BASE + CCCD_ENTRY_OFFSET)

/* Peripheral base addresses and aperture sizes */
#define CCCD_UART0_BASE        ((uintptr_t)0x40000000u)
#define CCCD_UART0_SIZE        (0x00001000u)

#define CCCD_AES_BASE          ((uintptr_t)0x40001000u)
#define CCCD_AES_SIZE          (0x00000100u)

#define CCCD_HMAC_BASE         ((uintptr_t)0x40002000u)
#define CCCD_HMAC_SIZE         (0x00002000u)

#define CCCD_KMAC_BASE         ((uintptr_t)0x40004000u)
#define CCCD_KMAC_SIZE         (0x00001000u)

#define CCCD_ENTROPY_SRC_BASE  ((uintptr_t)0x40005000u)
#define CCCD_ENTROPY_SRC_SIZE  (0x00000100u)

#define CCCD_CSRNG_BASE        ((uintptr_t)0x40006000u)
#define CCCD_CSRNG_SIZE        (0x00000100u)

#define CCCD_EDN_BASE          ((uintptr_t)0x40007000u)
#define CCCD_EDN_SIZE          (0x00000080u)

#define CCCD_FLASH_CTRL_BASE   ((uintptr_t)0x40008000u)
#define CCCD_FLASH_CTRL_SIZE   (0x00000200u)

#define CCCD_ISO7816_BASE      ((uintptr_t)0x40009000u)
#define CCCD_ISO7816_SIZE      (0x00001000u)

#define CCCD_MONT_BASE         ((uintptr_t)0x4000A000u)
#define CCCD_MONT_SIZE         (0x00001000u)

#define CCCD_UART1_BASE        ((uintptr_t)0x4000B000u)
#define CCCD_UART1_SIZE        (0x00001000u)

#define CCCD_BOOT_CTRL_BASE    ((uintptr_t)0x4000C000u)
#define CCCD_BOOT_CTRL_SIZE    (0x00000100u)

#define CCCD_ISO14443_BASE     ((uintptr_t)0x4000D000u)
#define CCCD_ISO14443_SIZE     (0x00001000u)

#define CCCD_OTBN_BASE         ((uintptr_t)0x40010000u)
#define CCCD_OTBN_SIZE         (0x00010000u)

/* System clock and default UART baud rate */
#define CCCD_CLOCK_HZ          (7372800u)
#define CCCD_UART_BAUD         (115200u)

#ifdef __cplusplus
}
#endif

#endif /* CCCD_MEMMAP_H_ */
