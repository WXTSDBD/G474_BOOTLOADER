/*
 * cpu_boot.c — 向量检查与跳转应用。
 */
#include "cpu_boot.h"
#include "boot_log.h"

#include "stm32g4xx_hal.h"
#include "usart.h"

#include <stdint.h>

typedef void (*pFunction)(void);

/* 检查向量表首字是否为 Cortex-M 合法主栈指针（G4 SRAM 区）。 */
uint8_t cpu_boot_is_app_vector_valid(uint32_t addr)
{
    if (((*(__IO uint32_t *)addr) & 0x2FFE0000U) == 0x20000000U) {
        return 1U;
    }
    return 0U;
}

/* 关中断、清 Fault 使能、设 VTOR、关闭 Boot 使用的 UART/GPIO/SysTick，置 MSP 后跳 Reset_Handler。 */
void cpu_boot_jump_to_app(uint32_t application_address)
{
    if (((*(__IO uint32_t *)application_address) & 0x2FFE0000U) != 0x20000000U) {
        return;
    }

    pFunction jump_to_app;
    uint32_t app_entry = *(__IO uint32_t *)(application_address + 4U); // Reset_Handler 地址

    boot_log("app entry: 0x%lX\r\n", (unsigned long)app_entry);

    __disable_irq();
    SCB->SHCSR &= ~(SCB_SHCSR_USGFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_MEMFAULTENA_Msk);

    SCB->VTOR = application_address;

    HAL_UART_DeInit(&huart3);
    __HAL_RCC_USART1_CLK_DISABLE();
    __HAL_RCC_GPIOA_CLK_DISABLE();

    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;

    __set_MSP(*(__IO uint32_t *)application_address);
    jump_to_app = (pFunction)app_entry;
    jump_to_app();
}
