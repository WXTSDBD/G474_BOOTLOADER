/**
 * @file boot_state.h
 * @brief Bootloader high-level state (telemetry / future rollback & monitoring hooks).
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
    /** Goal 4: valid app but max boot attempts — staying for UART OTA */
    BOOT_STATE_GOAL4_BLOCKED,
    BOOT_STATE_ERROR,
    /*
     * Future extension (insert new phases before JUMP or ERROR as needed):
     *   image CRC/signature verify, dual-bank copy, rollback counter,
     *   BOOT_STATE_MONITOR_APP, BOOT_STATE_ROLLBACK_PENDING, ...
     */
} boot_state_t;

void boot_state_set(boot_state_t s);
boot_state_t boot_state_get(void);

/** Short ASCII name for UART / telemetry (goal 7). */
const char *boot_state_str(boot_state_t s);

/** Run full cold-boot flow (same behavior as previous main USER block). @a work_buf size >= BOOT_MAX_BIN_SIZE. */
void boot_state_run(uint8_t *work_buf);

#endif /* BOOT_STATE_H */
