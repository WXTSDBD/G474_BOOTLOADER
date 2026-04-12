/*
 * fpt.h — 片内 Flash 擦写封装（实现仅依赖 HAL，本头不 include HAL）。
 */
#ifndef FPT_H
#define FPT_H

#include <stdint.h>

typedef enum {
    FPT_OK = 0U,
    FPT_ERROR = 1U
} fpt_status_t;

/* start_addr/size：连续页范围；按 G4 页擦除 */
fpt_status_t fpt_erase_range(uint32_t start_addr, uint32_t size);

/* page_address：须为某 Flash 页起始对齐地址 */
fpt_status_t fpt_erase_page(uint32_t page_address);

/* address：双字对齐；data：8 字节（不足时高半部按 HAL 行为） */
fpt_status_t fpt_program_word(uint32_t address, uint64_t data);

/* dst_start：8 字节对齐；length：总字节，尾端零填充到最后一个 doubleword */
fpt_status_t fpt_program_region(const uint8_t *buf, uint32_t dst_start, uint32_t length);

#endif /* FPT_H */
