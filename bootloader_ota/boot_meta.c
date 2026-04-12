#include "boot_meta.h"
#include "boot_config.h"
#include "boot_log.h"
#include "ext_ota_layout.h"
#include "fpt.h"

#include "stm32g4xx_hal.h"
#include "stm32g4xx_hal_flash.h"

#include <stddef.h>
#include <string.h>

#if (BOOT_METADATA_PAGE_START + 0xFCU) != BOOT_UPDATE_FLAG_ADDR
#error "boot_meta_t.update_flag must match BOOT_UPDATE_FLAG_ADDR"
#endif

typedef char boot_meta_size_chk[(sizeof(boot_meta_t) == 256U) ? 1 : -1];
typedef char boot_meta_off_chk[(offsetof(boot_meta_t, update_flag) == 0xFCU) ? 1 : -1];
typedef char boot_meta_ext_chk[(offsetof(boot_meta_t, ext_staged_len) == 17U) ? 1 : -1];

void boot_meta_default(boot_meta_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->magic = BOOT_META_MAGIC;
    out->version = BOOT_META_VERSION;
    out->active_slot = BOOT_META_SLOT_A;
    out->pending_slot = BOOT_META_SLOT_NONE;
    out->boot_attempts = 0U;
    out->health_ok = 0U;
    out->upgrade_state = BOOT_EXT_UPGRADE_IDLE;
    out->ota_target_slot = BOOT_OTA_TARGET_USE_INACTIVE;
    out->ext_staged_len = 0U;
    out->ext_staged_slot = 0U;
    out->last_install_slot = BOOT_META_SLOT_NONE;
    memset(out->reserved, 0, sizeof(out->reserved));
    out->update_flag = 0xFFFFFFFFU;
}

bool boot_meta_load(boot_meta_t *out)
{
    if (out == NULL) {
        return false;
    }

    memcpy(out, (const void *)BOOT_METADATA_PAGE_START, sizeof(boot_meta_t));

    if (out->magic == BOOT_META_MAGIC && out->version == BOOT_META_VERSION) {
        if (out->active_slot == BOOT_META_SLOT_B) {
            boot_log("[meta] normalize active_slot B -> A (single-slot)\r\n");
            out->active_slot = BOOT_META_SLOT_A;
        }
        if (out->pending_slot != BOOT_META_SLOT_NONE) {
            out->pending_slot = BOOT_META_SLOT_NONE;
        }
        if (out->ota_target_slot != BOOT_META_SLOT_A && out->ota_target_slot != BOOT_META_SLOT_B
            && out->ota_target_slot != BOOT_OTA_TARGET_USE_INACTIVE) {
            out->ota_target_slot = BOOT_OTA_TARGET_USE_INACTIVE;
        }
        if (out->ext_staged_slot >= EXT_OTA_SLOT_COUNT) {
            out->ext_staged_slot = 0U;
        }
        if (out->ext_ota_staging_cursor >= EXT_OTA_SLOT_COUNT) {
            out->ext_ota_staging_cursor = 0U;
        }
        if (out->upgrade_state != BOOT_EXT_UPGRADE_PENDING) {
            out->ext_staged_len = 0U;
            out->ext_staged_slot = 0U;
        } else if (out->ext_staged_len == 0U || out->ext_staged_len > EXT_OTA_SLOT_SIZE) {
            boot_log("[ext_ota] meta: invalid ext_staged_len %lu, clear pending\r\n",
                     (unsigned long)out->ext_staged_len);
            out->upgrade_state = BOOT_EXT_UPGRADE_IDLE;
            out->ext_staged_len = 0U;
            out->ext_staged_slot = 0U;
        }
        if (out->last_install_slot >= EXT_OTA_SLOT_COUNT) {
            out->last_install_slot = BOOT_META_SLOT_NONE;
        }
        return true;
    }

    /* Preserve raw update_flag when only APP wrote BOOT_UPDATE_FLAG (rest of page still erased). */
    uint32_t flash_update_flag = out->update_flag;

    boot_meta_default(out);
    out->update_flag = flash_update_flag;
    return false;
}

void boot_meta_dump(const boot_meta_t *m, bool valid_from_flash)
{
    if (m == NULL) {
        return;
    }

    boot_log("meta: %s (phase3)\r\n", valid_from_flash ? "from flash" : "defaults + preserved update_flag if any");
    boot_log("  magic 0x%08lX ver %lu\r\n", (unsigned long)m->magic, (unsigned long)m->version);
    boot_log("  active_slot %u pending %u attempts %u health_ok %u upgrade_state 0x%08lX\r\n",
             (unsigned)m->active_slot, (unsigned)m->pending_slot, (unsigned)m->boot_attempts,
             (unsigned)m->health_ok, (unsigned long)m->upgrade_state);
    boot_log("  ext_staged: len %lu SPI slot %u\r\n", (unsigned long)m->ext_staged_len,
             (unsigned)m->ext_staged_slot);
    boot_log("  ext_ota: next_paged_slot=%u hist_len[0..2]=%lu %lu %lu\r\n",
             (unsigned)m->ext_ota_staging_cursor, (unsigned long)m->ext_slot_image_len[0],
             (unsigned long)m->ext_slot_image_len[1], (unsigned long)m->ext_slot_image_len[2]);
    boot_log("  ext_ota: last_install_slot=%u (0xFF=none)\r\n", (unsigned)m->last_install_slot);
    boot_log("  ota_target_slot %u (legacy; single internal slot A)\r\n", (unsigned)m->ota_target_slot);
    boot_log("  update_flag 0x%08lX @ meta+0xFC\r\n", (unsigned long)m->update_flag);
}

bool boot_meta_commit(const boot_meta_t *in)
{
    if (in == NULL) {
        return false;
    }

    if (fpt_erase_page(BOOT_METADATA_PAGE_START) != FPT_OK) {
        boot_log("meta commit: erase page FAIL\r\n");
        return false;
    }

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_BSY | FLASH_FLAG_PROGERR | FLASH_SR_WRPERR | FLASH_FLAG_EOP);

    for (uint32_t off = 0U; off < (uint32_t)sizeof(boot_meta_t); off += 8U) {
        uint64_t w = 0U;
        uint8_t copy_len = (off + 8U > sizeof(boot_meta_t)) ? (sizeof(boot_meta_t) - off) : 8U;
        memcpy(&w, (const uint8_t *)in + off, copy_len);
        uint32_t addr = BOOT_METADATA_PAGE_START + off;
        __disable_irq();
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, w) != HAL_OK) {
            __enable_irq();
            boot_log("meta commit: program failed @0x%lX\r\n", (unsigned long)addr);
            HAL_FLASH_Lock();
            return false;
        }
        if (FLASH_WaitForLastOperation(500U) != HAL_OK) {
            __enable_irq();
            boot_log("meta commit: wait fail @0x%lX\r\n", (unsigned long)addr);
            HAL_FLASH_Lock();
            return false;
        }
        __enable_irq();
    }

    HAL_FLASH_Lock();
    boot_log("meta commit ok (%u B)\r\n", (unsigned)sizeof(boot_meta_t));
    return true;
}
