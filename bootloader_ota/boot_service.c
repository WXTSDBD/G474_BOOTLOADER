#include "boot_service.h"
#include "board_led.h"
#include "boot_config.h"
#include "boot_log.h"
#include "boot_meta.h"
#include "boot_state.h"
#include "cpu_boot.h"
#include "download.h"
#include "fpt.h"
#include "ota_image.h"
#include "paged_download.h"

#include "stm32g4xx_hal.h"
#include "usart.h"
#include "stm32g4xx_hal_flash.h"
#include "stm32g4xx_hal_flash_ex.h"

#include <string.h>

/** Inactive slot = the other of A/B from normalized active_slot. */
static uint8_t service_inactive_slot_id(const boot_meta_t *meta)
{
    uint8_t act = meta->active_slot;
    if (!service_slot_id_valid(act)) {
        act = BOOT_META_SLOT_A;
    }
    return (act == BOOT_META_SLOT_A) ? BOOT_META_SLOT_B : BOOT_META_SLOT_A;
}

/**
 * Phase 5 step 2: pick application entry address from meta.
 * Prefer pending_slot when it is A/B and its vector table is valid (trial boot).
 * Otherwise use active_slot (invalid id -> slot A). Sets *jump_base_out to 0 if none.
 */
static void service_pick_boot_base(const boot_meta_t *meta, uint32_t *jump_base_out)
{
    uint32_t jump_base = 0U;

    if (meta == NULL || jump_base_out == NULL) {
        return;
    }
    *jump_base_out = 0U;

    if (service_slot_id_valid(meta->pending_slot)) {
        uint32_t pb = service_slot_base(meta->pending_slot);
        if (cpu_boot_is_app_vector_valid(pb)) {
            jump_base = pb;
            boot_log("[ab] trial pending slot=%u base=0x%08lX\r\n", (unsigned)meta->pending_slot,
                     (unsigned long)pb);
        } else {
            boot_log("[ab] pending slot=%u base=0x%08lX vector invalid, try active\r\n",
                     (unsigned)meta->pending_slot, (unsigned long)pb);
        }
    }

    if (jump_base == 0U) {
        uint8_t act = meta->active_slot;
        if (!service_slot_id_valid(act)) {
            boot_log("[ab] active_slot=%u invalid, use slot A\r\n", (unsigned)act);
            act = BOOT_META_SLOT_A;
        }
        uint32_t ab = service_slot_base(act);
        if (cpu_boot_is_app_vector_valid(ab)) {
            jump_base = ab;
            boot_log("[ab] boot active slot=%u base=0x%08lX\r\n", (unsigned)act, (unsigned long)ab);
        } else {
            boot_log("[ab] active slot=%u base=0x%08lX vector invalid\r\n", (unsigned)act,
                     (unsigned long)ab);
        }
    }

    *jump_base_out = jump_base;
}

bool service_slot_id_valid(uint8_t slot_id)
{
    return (slot_id == BOOT_META_SLOT_A || slot_id == BOOT_META_SLOT_B) ? true : false;
}

uint32_t service_slot_base(uint8_t slot_id)
{
    switch (slot_id) {
    case BOOT_META_SLOT_A:
        return BOOT_SLOT_A_START;
    case BOOT_META_SLOT_B:
        return BOOT_SLOT_B_START;
    default:
        return 0U;
    }
}

uint32_t service_slot_size(uint8_t slot_id)
{
    switch (slot_id) {
    case BOOT_META_SLOT_A:
        return BOOT_SLOT_A_SIZE;
    case BOOT_META_SLOT_B:
        return BOOT_SLOT_B_SIZE;
    default:
        return 0U;
    }
}

void service_log_boot_banner(void)
{
    boot_log("bootloader start\r\n");
    boot_log("VTOR (early): 0x%lX\r\n", (unsigned long)SCB->VTOR);
    boot_log("phase0 layout: OTA slot max %lu B, metadata page 0x%08lX\r\n",
             (unsigned long)BOOT_APP_SLOT_SIZE_MAX, (unsigned long)BOOT_METADATA_PAGE_START);
    boot_log("[slot] A 0x%08lX %lu B | B 0x%08lX %lu B | contiguous to meta: %lu B\r\n",
             (unsigned long)service_slot_base(BOOT_META_SLOT_A),
             (unsigned long)service_slot_size(BOOT_META_SLOT_A),
             (unsigned long)service_slot_base(BOOT_META_SLOT_B),
             (unsigned long)service_slot_size(BOOT_META_SLOT_B),
             (unsigned long)BOOT_APP_SLOT_SIZE_MAX);

    boot_meta_t meta;
    bool meta_ok = boot_meta_load(&meta);
    boot_meta_dump(&meta, meta_ok);
}

void service_handle_reset_boot_decision(void)
{
    boot_meta_t meta;
    (void)boot_meta_load(&meta);

    boot_log("update flag (meta @+0xFC): 0x%lX\r\n", (unsigned long)meta.update_flag);

    if (meta.update_flag == BOOT_UPDATE_FLAG) {
        boot_log("update flag set, UART download mode; clearing via meta commit\r\n");
        meta.update_flag = 0xFFFFFFFFU;
        boot_meta_commit(&meta);
        boot_log("update flag after clear: 0x%lX\r\n",
                 (unsigned long)(*(__IO uint32_t *)BOOT_UPDATE_FLAG_ADDR));
    } else {
        boot_log("no update flag\r\n");
        uint32_t jump_base = 0U;
        service_pick_boot_base(&meta, &jump_base);
        if (jump_base != 0U) {
#if BOOT_GOAL4_ENABLE
            if (meta.boot_attempts >= (uint8_t)BOOT_MAX_BOOT_ATTEMPTS) {
                const bool trial_pending = service_slot_id_valid(meta.pending_slot);

                if (trial_pending) {
                    boot_log("[ab] rollback: pending_slot %u -> NONE (goal4 max, trial abandoned)\r\n",
                             (unsigned)meta.pending_slot);
                    meta.pending_slot = BOOT_META_SLOT_NONE;
                }

                uint8_t act = meta.active_slot;
                if (!service_slot_id_valid(act)) {
                    act = BOOT_META_SLOT_A;
                }

                uint32_t rollback_base = 0U;
                bool change_active = false;
                uint8_t new_active = act;

                if (trial_pending) {
                    uint32_t ab = service_slot_base(act);
                    if (cpu_boot_is_app_vector_valid(ab)) {
                        rollback_base = ab;
                        boot_log("[ab] rollback: boot previous active slot=%u base=0x%08lX\r\n",
                                 (unsigned)act, (unsigned long)ab);
                    }
                } else {
                    uint8_t other = service_inactive_slot_id(&meta);
                    uint32_t ob = service_slot_base(other);
                    if (cpu_boot_is_app_vector_valid(ob)) {
                        rollback_base = ob;
                        change_active = true;
                        new_active = other;
                        boot_log("[ab] rollback: active_slot %u -> %u (alternate valid) base=0x%08lX\r\n",
                                 (unsigned)act, (unsigned)other, (unsigned long)ob);
                    }
                }

                if (rollback_base != 0U) {
                    if (change_active) {
                        meta.active_slot = new_active;
                    }
                    meta.boot_attempts = 0U;
                    meta.health_ok = 0U;
                    boot_meta_commit(&meta);
                    boot_log("valid app vector, jumping to 0x%08lX\r\n", (unsigned long)rollback_base);
                    cpu_boot_jump_to_app(rollback_base);
                    while (1) {
                        boot_log("jump returned (unexpected)\r\n");
                    }
                }

                boot_log("[goal4] max attempts (had att=%u): no valid rollback slot, UART OTA\r\n",
                         (unsigned)meta.boot_attempts);
                meta.boot_attempts = 0U;
                meta.health_ok = 0U;
                boot_meta_commit(&meta);
                boot_state_set(BOOT_STATE_GOAL4_BLOCKED);
            } else {
                uint8_t prev = meta.boot_attempts;
                meta.health_ok = 0U;
                if (meta.boot_attempts < 255U) {
                    meta.boot_attempts++;
                }
                boot_log("[goal4] record boot attempt: %u -> %u (max %u), health_ok cleared -> "
                         "meta commit\r\n",
                         (unsigned)prev, (unsigned)meta.boot_attempts,
                         (unsigned)BOOT_MAX_BOOT_ATTEMPTS);
                boot_meta_commit(&meta);
                boot_log("valid app vector, jumping to 0x%08lX\r\n", (unsigned long)jump_base);
                cpu_boot_jump_to_app(jump_base);
                while (1) {
                    boot_log("jump returned (unexpected)\r\n");
                }
            }
#else
            boot_log("valid app vector, jumping to 0x%08lX\r\n", (unsigned long)jump_base);
            cpu_boot_jump_to_app(jump_base);
            while (1) {
                boot_log("jump returned (unexpected)\r\n");
            }
#endif
        } else {
            boot_log("no valid app (pending/active), waiting for .bin over UART\r\n");
        }
    }
}

/** Shared by legacy one-shot OTA and paged OTA after flash is programmed. */
static void service_ota_commit_active_slot(uint8_t target_slot)
{
    boot_meta_t meta;
    (void)boot_meta_load(&meta);
    meta.active_slot = target_slot;
    meta.pending_slot = BOOT_META_SLOT_NONE;
    meta.ota_target_slot = BOOT_OTA_TARGET_USE_INACTIVE;
#if BOOT_GOAL4_ENABLE
    boot_log("[goal4] OTA done: active_slot=%u pending cleared, ota_target cleared, attempts %u -> 0, "
             "health_ok -> 0, meta commit\r\n",
             (unsigned)target_slot, (unsigned)meta.boot_attempts);
    meta.boot_attempts = 0U;
    meta.health_ok = 0U;
#else
    boot_log("[ab] OTA done: active_slot=%u pending cleared, ota_target cleared, meta commit\r\n",
             (unsigned)target_slot);
#endif
    boot_meta_commit(&meta);
}

download_result_t service_receive_ota_image(uint8_t *work_buf, uint32_t *size_out)
{
    return download_uart_recv_ota_image(work_buf, size_out);
}

download_result_t service_receive_ota_paged_step1(uint8_t *work_buf)
{
    uint8_t slot = 0U;
    download_result_t dr = download_paged_receive_and_program(work_buf, &slot);
    if (dr != DOWNLOAD_OK) {
        return dr;
    }
    service_ota_commit_active_slot(slot);
    return DOWNLOAD_OK;
}

download_result_t service_receive_ota_auto(uint8_t *work_buf)
{
    if (work_buf == NULL) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    /* One line must include both "[paged] wait header" and "wait for image size" for host probes; finish TX before Receive. */
    boot_log("[paged] wait header - wait for image size (4-byte probe: paged magic or LE total len)...\r\n");

    uint8_t pe[4];
    if (HAL_UART_Receive(&huart3, pe, 4U, (uint32_t)BOOT_DL_SIZE_TIMEOUT_MS) != HAL_OK) {
        boot_log("[ota] 4-byte probe timeout\r\n");
        return DOWNLOAD_ERR_SIZE_TIMEOUT;
    }

    uint32_t w = (uint32_t)pe[0] | ((uint32_t)pe[1] << 8U) | ((uint32_t)pe[2] << 16U) | ((uint32_t)pe[3] << 24U);

    if (w == OTA_PAGED_HDR_MAGIC) {
        /* Do not boot_log here: host sends 16 B in one burst; blocking TX before the remaining 12 B
         * HAL_UART_Receive can overrun RX and NACK. Routing is logged from paged_download as hdr ok. */
        uint8_t slot = 0U;
        download_result_t dr = download_paged_receive_after_magic_prefix(pe, work_buf, &slot);
        if (dr != DOWNLOAD_OK) {
            return dr;
        }
        service_ota_commit_active_slot(slot);
        return DOWNLOAD_OK;
    }

    boot_log("[ota] routed: legacy full image\r\n");
    uint32_t bin_size = w;
    boot_log("image size: %lu bytes\r\n", (unsigned long)bin_size);
    if (bin_size == 0U || bin_size > BOOT_MAX_BIN_SIZE || bin_size > BOOT_APP_SLOT_SIZE_MAX) {
        boot_log("invalid size (RAM max %u, slot max %lu)\r\n", (unsigned)BOOT_MAX_BIN_SIZE,
                 (unsigned long)BOOT_APP_SLOT_SIZE_MAX);
        return DOWNLOAD_ERR_SIZE_INVALID;
    }

    download_result_t dr = download_uart_recv_payload(work_buf, bin_size);
    if (dr != DOWNLOAD_OK) {
        return dr;
    }
    if (!service_erase_and_program_app(work_buf, bin_size)) {
        boot_log("[ota] legacy program or meta failed\r\n");
        return DOWNLOAD_ERR_OTA_FLASH_FAILED;
    }
    return DOWNLOAD_OK;
}

bool service_erase_and_program_app(const uint8_t *buf, uint32_t image_size)
{
    bool wrapped;
    uint8_t hdr_slot;
    const uint8_t *payload;
    uint32_t payload_len;

    if (buf == NULL || image_size == 0U) {
        boot_log("[ab] OTA abort: empty image\r\n");
        return false;
    }

    if (!ota_image_resolve(buf, image_size, &wrapped, &hdr_slot, &payload, &payload_len)) {
        boot_log("[ab] OTA abort: OTA wrapper parse failed\r\n");
        return false;
    }

    boot_meta_t meta;
    (void)boot_meta_load(&meta);

    uint8_t target_slot;
    if (wrapped) {
        target_slot = hdr_slot;
        if ((meta.ota_target_slot == BOOT_META_SLOT_A || meta.ota_target_slot == BOOT_META_SLOT_B)
            && meta.ota_target_slot != target_slot) {
            boot_log("[ota] note: header slot=%u overrides meta ota_target_slot=%u\r\n", (unsigned)target_slot,
                     (unsigned)meta.ota_target_slot);
        }
        boot_log("[ab] program target from OTA header: slot=%u dst=0x%08lX cap=%lu B\r\n",
                 (unsigned)target_slot, (unsigned long)service_slot_base(target_slot),
                 (unsigned long)service_slot_size(target_slot));
    } else if (meta.ota_target_slot == BOOT_META_SLOT_A || meta.ota_target_slot == BOOT_META_SLOT_B) {
        target_slot = meta.ota_target_slot;
        boot_log("[ab] raw bin + meta ota_target_slot=%u dst=0x%08lX cap=%lu B (active_slot=%u)\r\n",
                 (unsigned)target_slot, (unsigned long)service_slot_base(target_slot),
                 (unsigned long)service_slot_size(target_slot), (unsigned)meta.active_slot);
    } else {
        target_slot = service_inactive_slot_id(&meta);
        boot_log("[ab] raw bin + inactive slot=%u dst=0x%08lX cap=%lu B (active_slot=%u)\r\n",
                 (unsigned)target_slot, (unsigned long)service_slot_base(target_slot),
                 (unsigned long)service_slot_size(target_slot), (unsigned)meta.active_slot);
    }

    uint32_t dst = service_slot_base(target_slot);
    uint32_t cap = service_slot_size(target_slot);

    if (payload_len > cap) {
        boot_log("[ab] OTA abort: payload %lu B > slot %u cap %lu B\r\n", (unsigned long)payload_len,
                 (unsigned)target_slot, (unsigned long)cap);
        return false;
    }

    boot_log("erasing OTA slot region...\r\n");
    BoardLed_SetMode(BOARD_LED_MODE_OTA_FLASHING);
    fpt_erase_range(dst, payload_len);

    boot_log("programming flash...\r\n");
    fpt_program_region(payload, dst, payload_len);
    boot_log("flash program done\r\n");

    service_ota_commit_active_slot(target_slot);

    return true;
}

void service_system_reset_after_ota(void)
{
    boot_log("[ab] NVIC_SystemReset -> cold boot from active_slot\r\n");
    // BoardLed_SetMode(BOARD_LED_MODE_OTA_SUCCESS);
    // {
    //     uint32_t t0 = HAL_GetTick();
    //     while ((HAL_GetTick() - t0) < 700U) {
    //         BoardLed_Poll();
    //     }
    // }
    HAL_NVIC_SystemReset();
    while (1) {
    }
}

void service_jump_to_application(void)
{
    boot_log("jumping to application...\r\n");
    boot_log("VTOR before jump: 0x%lX\r\n", (unsigned long)SCB->VTOR);
    cpu_boot_jump_to_app(BOOT_APP_START_ADDRESS);
}

const char *service_download_err_cstr(download_result_t dr)
{
    switch (dr) {
    case DOWNLOAD_ERR_SIZE_TIMEOUT:
        return "size recv timeout";
    case DOWNLOAD_ERR_IMAGE_TIMEOUT:
        return "image recv timeout";
    case DOWNLOAD_ERR_SIZE_INVALID:
        return "invalid image size";
    case DOWNLOAD_ERR_INVALID_ARG:
        return "download invalid arg";
    case DOWNLOAD_ERR_PAGED_HEADER:
        return "paged header bad/timeout";
    case DOWNLOAD_ERR_PAGED_PAGE:
        return "paged page timeout";
    case DOWNLOAD_ERR_PAGED_END:
        return "paged END bad/timeout";
    case DOWNLOAD_ERR_OTA_FLASH_FAILED:
        return "OTA flash/meta failed";
    default:
        return "download failed";
    }
}
