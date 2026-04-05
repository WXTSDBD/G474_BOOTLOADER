#include "boot_telemetry.h"
#include "boot_meta.h"
#include "boot_state.h"
#include "boot_log.h"

void boot_telemetry_log_line(void)
{
    boot_meta_t m;
    bool ok = boot_meta_load(&m);

    boot_log("[tel] state=%s meta=%s ustate=0x%08lX act=%u pend=%u ota_tgt=%u att=%u health=%u uf=0x%08lX\r\n",
             boot_state_str(boot_state_get()),
             ok ? "flash" : "default",
             (unsigned long)m.upgrade_state,
             (unsigned)m.active_slot,
             (unsigned)m.pending_slot,
             (unsigned)m.ota_target_slot,
             (unsigned)m.boot_attempts,
             (unsigned)m.health_ok,
             (unsigned long)m.update_flag);
}
