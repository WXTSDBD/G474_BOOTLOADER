/**
 * @file boot_log.h
 * @brief Minimal UART logging for bootloader (uses USART1 from CubeMX).
 */
#ifndef BOOT_LOG_H
#define BOOT_LOG_H

void boot_log(const char *fmt, ...);

#endif /* BOOT_LOG_H */
