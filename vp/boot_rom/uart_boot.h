#ifndef CCCD_UART_BOOT_H_
#define CCCD_UART_BOOT_H_

#include <stdbool.h>

void boot_uart1_log(const char *msg);
bool uart_boot_load(void);

#endif
