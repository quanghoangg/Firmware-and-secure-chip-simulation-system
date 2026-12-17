#ifndef CCCD_MEMMAP_H_
#define CCCD_MEMMAP_H_

/* Core memories */
#define CCCD_ROM_BASE        (0x00040000u)
#define CCCD_ROM_SIZE        (0x00004000u)

#define CCCD_SRAM_BASE       (0x10000000u)
#define CCCD_SRAM_SIZE       (0x00004000u)

#define CCCD_FLASH_BASE      (0x20000000u)
#define CCCD_FLASH_SIZE      (0x00010000u)
#define CCCD_FLASH_PAGE_SIZE (0x00000800u)

#define CCCD_ENTRY_OFFSET    (0x00000080u)
#define CCCD_FLASH_ENTRY     (CCCD_FLASH_BASE + CCCD_ENTRY_OFFSET)

/* System clock and boot UART parameters */
#define CCCD_CLOCK_HZ        (7372800u)
#define CCCD_UART_BAUD       (115200u)

/* Boot ROM peripheral base addresses */
#define CCCD_UART0_BASE       (0x40000000u)
#define CCCD_HMAC_BASE        (0x40002000u)
#define CCCD_ENTROPY_SRC_BASE (0x40005000u)
#define CCCD_CSRNG_BASE       (0x40006000u)
#define CCCD_FLASH_CTRL_BASE  (0x40008000u)
#define CCCD_MONT_BASE        (0x4000A000u)
#define CCCD_UART1_BASE       (0x4000B000u)
#define CCCD_UART1_SIZE       (0x00001000u)
#define CCCD_BOOT_CTRL_BASE   (0x4000C000u)
#define CCCD_BOOT_CTRL_SIZE   (0x00000100u)

#endif /* CCCD_MEMMAP_H_ */
