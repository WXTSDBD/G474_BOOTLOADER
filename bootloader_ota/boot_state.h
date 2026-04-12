/*
 * boot_state.h — Bootloader 高层状态（遥测 / 扩展钩子）。
 */
#ifndef BOOT_STATE_H
#define BOOT_STATE_H

#include <stdint.h>

typedef enum {
    BOOT_STATE_INIT = 0,
    BOOT_STATE_CHECK_UPDATE_PATH,
    BOOT_STATE_UART_OTA_RECV,
    BOOT_STATE_FLASH_PROGRAM,
    BOOT_STATE_JUMP_APPLICATION,
    BOOT_STATE_GOAL4_BLOCKED, // 合法向量但达最大启动次数，停留 UART
    BOOT_STATE_ERROR,
} boot_state_t;

void boot_state_set(boot_state_t s);
boot_state_t boot_state_get(void);

const char *boot_state_str(boot_state_t s);

/* work_buf 至少 BOOT_OTA_PAGE_SIZE（service_receive_ota_auto / 分页路径） */
void boot_state_run(uint8_t *work_buf);

#endif /* BOOT_STATE_H */
