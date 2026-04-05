#include "cpu_boot.h"
#include "boot_log.h"

#include "stm32g4xx_hal.h"
#include "usart.h"

#include <stdint.h>

typedef void (*pFunction)(void);

uint8_t cpu_boot_is_app_vector_valid(uint32_t addr)
{
    /* F103 SRAM 0x20000000..0x20004FFF: stack pointer in first word of vector table */
    if (((*(__IO uint32_t *)addr) & 0x2FFE0000U) == 0x20000000U) {
        return 1U;
    }
    return 0U;
}

void cpu_boot_jump_to_app(uint32_t application_address)
{
    if (((*(__IO uint32_t *)application_address) & 0x2FFE0000U) != 0x20000000U) {
        return;
    }

    pFunction jump_to_app;
    uint32_t app_entry = *(__IO uint32_t *)(application_address + 4U);

    boot_log("app entry: 0x%lX\r\n", (unsigned long)app_entry);

    __disable_irq();
    SCB->SHCSR &= ~(SCB_SHCSR_USGFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_MEMFAULTENA_Msk);

    /* Must match app link base (Slot A/B); app also sets VTOR in main after jump. */
    SCB->VTOR = application_address;

    HAL_UART_DeInit(&huart3);
    __HAL_RCC_USART1_CLK_DISABLE();
    __HAL_RCC_GPIOA_CLK_DISABLE();

    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;

    /* Match main.c: stay with IRQs masked through MSP set and branch. */
    __set_MSP(*(__IO uint32_t *)application_address);
    jump_to_app = (pFunction)app_entry;
    jump_to_app();
}
