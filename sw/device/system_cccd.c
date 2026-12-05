#include "cccd.h"

uint32_t SystemCoreClock;

void SystemInit(void) {
  SystemCoreClock = CCCD_CLOCK_HZ;
}
