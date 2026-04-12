/*
 * boot_log.c — UART 格式化输出。
 */
#include "boot_log.h"
#include "usart.h"
#include "stm32G4xx_hal.h"

#include <stdarg.h>
#include <stdio.h>

/* 格式化输出到 huart3，固定 128B 栈缓冲（避免 bootloader 堆分配）。 */
void boot_log(const char *fmt, ...)
{
    char buffer[128];
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if (len > 0) {
        HAL_UART_Transmit(&huart3, (uint8_t *)buffer, (uint16_t)len, 1000);
    }
}
