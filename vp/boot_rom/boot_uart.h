#ifndef CCCD_BOOT_UART_H_
#define CCCD_BOOT_UART_H_

#include <stddef.h>
#include <stdint.h>

// Configures UART1 for TX and writes a NUL-terminated log message.
void boot_uart1_log(const char *msg);

// Writes an unsigned 64-bit decimal integer to UART1.
void boot_uart1_log_u64(uint64_t val);

// Logs "<status> (<elapsed_cycles> cycles, <ms> ms)\r\n" to UART1.
void boot_uart1_log_timed_status(const char *status, uint64_t elapsed_cycles);

// Logs "\r<label>: [####----]  XX%" progress bar to UART1.
void boot_uart1_log_progress(const char *label, unsigned pct);

// Initializes UART0 for full-duplex boot protocol traffic.
void boot_uart0_init(void);

// Flushes UART0 TX and resets UART0 back to an idle disabled state.
void boot_uart0_deinit(void);

// Blocking UART0 byte/buffer I/O.
void boot_uart0_tx_byte(uint8_t byte);
void boot_uart0_tx(const uint8_t *data, size_t len);
uint8_t boot_uart0_rx_byte(void);
void boot_uart0_rx(uint8_t *data, size_t len);

#endif /* CCCD_BOOT_UART_H_ */
