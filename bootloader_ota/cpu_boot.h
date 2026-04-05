/**
 * @file cpu_boot.h
 * @brief CPU jump to application: VTOR, MSP, teardown (STM32F1 + USART1 used in bootloader).
 */
#ifndef CPU_BOOT_H
#define CPU_BOOT_H

#include <stdint.h>

uint8_t cpu_boot_is_app_vector_valid(uint32_t addr);
void cpu_boot_jump_to_app(uint32_t application_address);

#endif /* CPU_BOOT_H */
