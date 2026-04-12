/**
 * @file fpt.h
 * @brief Flash programming port — internal Flash erase / program (HAL in .c only).
 *
 * Uses @ref fpt_status_t so this header does not include STM32 HAL (ARMCC5 include order).
 */
#ifndef FPT_H
#define FPT_H

#include <stdint.h>

typedef enum {
    FPT_OK = 0U,
    FPT_ERROR = 1U
} fpt_status_t;

fpt_status_t fpt_erase_range(uint32_t start_addr, uint32_t size);
fpt_status_t fpt_erase_page(uint32_t page_address);
fpt_status_t fpt_program_word(uint32_t address, uint64_t data);

/** Program @a length bytes from @a buf to @a dst_start (8-byte aligned; last word zero-padded). */
fpt_status_t fpt_program_region(const uint8_t *buf, uint32_t dst_start, uint32_t length);

#endif /* FPT_H */
