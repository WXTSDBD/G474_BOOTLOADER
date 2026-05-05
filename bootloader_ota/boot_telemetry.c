/*
 * boot_telemetry.c — 单行遥测日志。
 */
#include "boot_telemetry.h"
#include "boot_config.h"
#include "boot_meta.h"
#include "boot_state.h"
#include "uart_log.h"

#include <stdbool.h>

/* 与上次相同则跳过，减少状态未变时的重复 [tel]。 */
static bool s_tel_inited;
static boot_state_t s_last_st;
static uint32_t s_last_ustate;
static uint32_t s_last_uf;
static uint8_t s_last_health;
static uint8_t s_last_att;

/* 打一行 [tel]：当前 boot_state、meta 是否来自 Flash、升级状态与槽/计数/更新标志。 */
void boot_telemetry_log_line(void)
{
    boot_meta_t m;
    bool ok = boot_meta_load(&m);
    boot_state_t st = boot_state_get();

#if !BOOT_LOG_VERBOSE
    if (s_tel_inited && st == s_last_st && m.upgrade_state == s_last_ustate && m.update_flag == s_last_uf
        && m.health_ok == s_last_health && m.boot_attempts == s_last_att) {
        return;
    }
    s_tel_inited = true;
    s_last_st = st;
    s_last_ustate = m.upgrade_state;
    s_last_uf = m.update_flag;
    s_last_health = m.health_ok;
    s_last_att = m.boot_attempts;
#endif

    LOGI("[tel] state=%s meta=%s ustate=0x%08lX act=%u pend=%u ota_tgt=%u att=%u health=%u uf=0x%08lX\r\n",
         boot_state_str(st),
         ok ? "flash" : "default",
         (unsigned long)m.upgrade_state,
         (unsigned)m.active_slot,
         (unsigned)m.pending_slot,
         (unsigned)m.ota_target_slot,
         (unsigned)m.boot_attempts,
         (unsigned)m.health_ok,
         (unsigned long)m.update_flag);
}
