#ifndef FLASH_SELFTEST_H
#define FLASH_SELFTEST_H

#include "w25qxx.h"

/**
 * Functional test + sector stress test with same LED behavior as previous main.c.
 * Call after W25QXX_Init_Device() succeeds.
 */
void FlashSelfTest_Run(W25QXX_Handle *hflash);

#endif /* FLASH_SELFTEST_H */
