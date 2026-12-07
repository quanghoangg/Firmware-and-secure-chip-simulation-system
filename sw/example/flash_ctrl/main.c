#include "cccd.h"
#include "cccd_hal_flash.h"
#include "cccd_hal_uart.h"

static void print(const UART_HandleTypeDef *uart, const char *message) {
  size_t length = 0;
  while (message[length] != '\0') {
    ++length;
  }
  HAL_UART_Transmit(uart, (const uint8_t *)message, length);
}

static void run_demo(const UART_HandleTypeDef *uart) {
  const FLASH_HandleTypeDef flash = {.Instance = CCCD_FLASH_CTRL_BASE};
  const uintptr_t page = CCCD_FLASH_BASE + CCCD_FLASH_SIZE - CCCD_FLASH_PAGE_SIZE;
  // Start one word before the next 64-byte program window.
  const uintptr_t address = page + 60;
  static const uint32_t pattern[] = {0x13579bdf, 0x2468ace0, 0xa5a55a5a, 0x01234567};
  enum { kWordCount = sizeof(pattern) / sizeof(pattern[0]) };
  uint32_t readback[kWordCount];

  if (HAL_FLASH_Init(&flash) != HAL_OK ||
      HAL_FLASH_ConfigureDataRegion(&flash, 0, page, 1, true) != HAL_OK) {
    print(uart, "Flash setup failed\r\n");
    return;
  }
  if (HAL_FLASH_ErasePage(&flash, page) != HAL_OK) {
    print(uart, "Flash erase failed\r\n");
    return;
  }
  print(uart, "Flash erase OK\r\n");

  if (HAL_FLASH_Program(&flash, address, pattern, kWordCount) != HAL_OK) {
    print(uart, "Flash program failed\r\n");
    return;
  }
  print(uart, "Flash program OK\r\n");

  if (HAL_FLASH_Read(&flash, address, readback, kWordCount) != HAL_OK) {
    print(uart, "Flash read failed\r\n");
    return;
  }
  for (size_t i = 0; i < kWordCount; ++i) {
    if (readback[i] != pattern[i]) {
      print(uart, "Flash readback mismatch\r\n");
      return;
    }
  }
  print(uart, "Flash readback OK\r\n");

  if (HAL_FLASH_ErasePage(&flash, page) != HAL_OK ||
      HAL_FLASH_Read(&flash, address, readback, kWordCount) != HAL_OK) {
    print(uart, "Flash cleanup failed\r\n");
    return;
  }
  for (size_t i = 0; i < kWordCount; ++i) {
    if (readback[i] != UINT32_MAX) {
      print(uart, "Flash erase verification failed\r\n");
      return;
    }
  }
  print(uart, "Flash demo PASS\r\n");
}

int main(void) {
  const UART_HandleTypeDef uart = {
      .Instance = CCCD_UART0_BASE,
      .ClockHz = SystemCoreClock,
      .BaudRate = CCCD_UART_BAUD,
  };
  if (HAL_UART_Init(&uart) != HAL_OK) {
    return 1;
  }

  print(&uart, "Flash terminal. Press Enter to run the erase/program/read demo.\r\n");
  print(&uart, "flash> ");

  bool skip_lf = false;
  uint8_t key;
  while (HAL_UART_Receive(&uart, &key, 1) == HAL_OK) {
    if (key == '\n' && skip_lf) {
      skip_lf = false;
      continue;
    }
    skip_lf = key == '\r';
    if (key == '\r' || key == '\n') {
      print(&uart, "\r\n");
      run_demo(&uart);
      print(&uart, "flash> ");
    }
  }
  return 1;
}
