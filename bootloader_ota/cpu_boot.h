/*
 * cpu_boot.h — 跳转应用：VTOR、MSP、关闭 Boot 所用外设（STM32G4）。
 */
#ifndef CPU_BOOT_H
#define CPU_BOOT_H

#include <stdint.h>

/* addr：应用向量表基址（通常为 BOOT_SLOT_A_START）；返回 1 表示栈顶在 SRAM 合法范围 */
uint8_t cpu_boot_is_app_vector_valid(uint32_t addr);

/* application_address：向量表起始；入口为 application_address+4 的 Reset_Handler */
void cpu_boot_jump_to_app(uint32_t application_address);

#endif /* CPU_BOOT_H */
