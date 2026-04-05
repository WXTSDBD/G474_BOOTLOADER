#include "fpt.h"
#include "boot_config.h"
#include "boot_layout.h"
#include "boot_log.h"

#include "stm32g4xx_hal.h"
#include "stm32g4xx_hal_flash.h"
#include "stm32g4xx_hal_flash_ex.h"

#include <string.h>

void fpt_erase_range(uint32_t start_addr, uint32_t size)
{
    FLASH_EraseInitTypeDef erase_init;
    uint32_t page_error = 0xFFFFFFFFU;

    uint32_t end_addr = start_addr + size - 1U;
    uint32_t start_page = (start_addr - FLASH_BASE) / FLASH_PAGE_SIZE;
    uint32_t end_page = (end_addr - FLASH_BASE) / FLASH_PAGE_SIZE;
    uint32_t page_count = end_page - start_page + 1U;

    erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
    erase_init.Banks = FLASH_BANK_1;
    erase_init.Page = start_page;          // 改为页号
    erase_init.NbPages = page_count;

    HAL_FLASH_Unlock();
    __disable_irq();

    if (HAL_FLASHEx_Erase(&erase_init, &page_error) == HAL_OK && page_error == 0xFFFFFFFFU) {
        boot_log("erase range ok, pages %lu\r\n", (unsigned long)page_count);
    } else {
        boot_log("erase range fail, page err 0x%lX\r\n", (unsigned long)page_error);
        while (1) { }
    }

    __enable_irq();
    HAL_FLASH_Lock();
}

void fpt_erase_page(uint32_t page_address)
{
    FLASH_EraseInitTypeDef erase_init;
    uint32_t page_error = 0xFFFFFFFFU;

    HAL_FLASH_Unlock();

    uint32_t page_index = (page_address - FLASH_BASE) / FLASH_PAGE_SIZE;

    erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
    erase_init.Banks = FLASH_BANK_1;
    erase_init.Page = page_index;          // 改为页号
    erase_init.NbPages = 1U;

    if (HAL_FLASHEx_Erase(&erase_init, &page_error) != HAL_OK) {
        boot_log("Flash erase fail, page err 0x%lX\r\n", (unsigned long)page_error);
    } else {
        boot_log("Flash erase ok\r\n");
    }

    HAL_FLASH_Lock();
}

void fpt_program_word(uint32_t address, uint64_t data)
{
    if (address < BOOT_FLASH_REGION_START || address >= BOOT_FLASH_REGION_END) {
        boot_log("addr out of range: 0x%lX\r\n", (unsigned long)address);
        return;
    }
    if ((address % 4U) != 0U) {
        boot_log("addr not aligned: 0x%lX\r\n", (unsigned long)address);
        return;
    }

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_BSY | FLASH_FLAG_PROGERR | FLASH_FLAG_WRPERR | FLASH_FLAG_EOP);

    if (__HAL_FLASH_GET_FLAG(FLASH_FLAG_BSY) != RESET) {
        boot_log("Flash busy\r\n");
        HAL_FLASH_Lock();
        return;
    }

    __disable_irq();
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, address, data) == HAL_OK) {
        if (FLASH_WaitForLastOperation(500U) != HAL_OK) {
            boot_log("program wait fail: 0x%lX\r\n", (unsigned long)address);
        }
    } else {
        boot_log("program fail: 0x%lX\r\n", (unsigned long)address);
    }
    __enable_irq();

    HAL_FLASH_Lock();
}

void fpt_program_region(const uint8_t *buf, uint32_t dst_start, uint32_t length)
{
    if (buf == NULL || length == 0U) return;
    if (dst_start < BOOT_FLASH_REGION_START || (dst_start + length) > BOOT_FLASH_REGION_END) {
        boot_log("fpt_program_region: range out of bounds\r\n");
        return;
    }
    if ((dst_start % 8U) != 0U) {   // 改为 8 字节对齐
        boot_log("fpt_program_region: dst not aligned to 8\r\n");
        return;
    }

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_BSY | FLASH_FLAG_PROGERR | FLASH_FLAG_WRPERR | FLASH_FLAG_EOP);

    uint32_t page0 = dst_start & ~(BOOT_FLASH_PAGE_SIZE - 1U);
    uint32_t last_byte = dst_start + length - 1U;
    uint32_t page_last = last_byte & ~(BOOT_FLASH_PAGE_SIZE - 1U);
    uint32_t total_pages = (page_last - page0) / BOOT_FLASH_PAGE_SIZE + 1U;

    for (uint32_t i = 0U; i < length; i += 8U) {
        uint32_t addr = dst_start + i;
        uint64_t w = 0U;   // 改为 64 位
        uint8_t copy_len = (uint8_t)((i + 8U > length) ? (length - i) : 8U);
        memcpy(&w, buf + i, copy_len);

        __disable_irq();
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, w) != HAL_OK) {
            __enable_irq();
            boot_log("program fail: 0x%lX\r\n", (unsigned long)addr);
            HAL_FLASH_Lock();
            return;
        }
        if (FLASH_WaitForLastOperation(500U) != HAL_OK) {
            __enable_irq();
            boot_log("program wait fail: 0x%lX\r\n", (unsigned long)addr);
            HAL_FLASH_Lock();
            return;
        }
        __enable_irq();

        // 页日志判断修正
        {
            uint32_t page_base = addr & ~(BOOT_FLASH_PAGE_SIZE - 1U);
            uint32_t page_done = ((addr + 8U) - page_base) == BOOT_FLASH_PAGE_SIZE; // 改为 +8U
            uint32_t end_buf = (i + 8U) >= length;                                   // 改为 +8U
            if (page_done != 0U || end_buf != 0U) {
                uint32_t cur_page = (page_base - page0) / BOOT_FLASH_PAGE_SIZE + 1U;
                boot_log("prog [%lu/%lu] 0x%08lX\r\n", (unsigned long)cur_page, (unsigned long)total_pages,
                         (unsigned long)page_base);
            }
        }
    }

    HAL_FLASH_Lock();
}
