/**
 * @file fpt.h
 * @brief Flash programming port - STM32F1 HAL (erase / program).
 */
#ifndef FPT_H
#define FPT_H

#include <stdint.h>

void fpt_erase_range(uint32_t start_addr, uint32_t size);
void fpt_erase_page(uint32_t page_address);
void fpt_program_word(uint32_t address, uint64_t data);

/** Program @a length bytes from @a buf to @a dst_start (word-aligned; last word zero-padded). Logs once per flash page. */
void fpt_program_region(const uint8_t *buf, uint32_t dst_start, uint32_t length);

#endif /* FPT_H */
