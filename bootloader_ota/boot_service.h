/**
 * @file boot_service.h
 * @brief Boot orchestration: update flag, UART image, A/B OTA target slot, jump, Goal 4, slot map.
 */
#ifndef BOOT_SERVICE_H
#define BOOT_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "boot_meta.h"
#include "download.h"

/** @c slot_id: @ref BOOT_META_SLOT_A or @ref BOOT_META_SLOT_B (phase 5 map). */
bool service_slot_id_valid(uint8_t slot_id);

/** Flash base for @a slot_id; @c 0 if invalid (caller should use @ref service_slot_id_valid first). */
uint32_t service_slot_base(uint8_t slot_id);

/** Max image bytes that fit in @a slot_id; @c 0 if invalid. */
uint32_t service_slot_size(uint8_t slot_id);

/** Log banner and VTOR after UART is ready. */
void service_log_boot_banner(void);

/**
 * If update flag is set: erase flag page. If no flag: pick jump base from meta (pending trial, else active_slot),
 * vector-check, Goal4, then jump (blocks forever if jump returns). Otherwise log and return (UART OTA path).
 */
void service_handle_reset_boot_decision(void);

/** Full UART pull into @a work_buf; on success *size_out is image length. */
download_result_t service_receive_ota_image(uint8_t *work_buf, uint32_t *size_out);

/**
 * Paged OTA: @a work_buf must hold at least @ref BOOT_OTA_PAGE_SIZE bytes.
 * Receive+program via @ref download_paged_receive_and_program, then meta commit like legacy OTA.
 */
download_result_t service_receive_ota_paged_step1(uint8_t *work_buf);

/**
 * Auto-detect: first 4 B LE == @ref OTA_PAGED_HDR_MAGIC -> paged (recv +12 B hdr); else legacy LE size + payload.
 * @a work_buf must fit @ref BOOT_MAX_BIN_SIZE for legacy and @ref BOOT_OTA_PAGE_SIZE for paged path.
 */
download_result_t service_receive_ota_auto(uint8_t *work_buf);

/**
 * Parse @a buf (length @a image_size): if @ref OTA_IMAGE_MAGIC 32-byte header present, program payload only
 * to header target_slot; else legacy raw bin using meta.ota_target_slot or inactive slot.
 * Logs `[ota] image layout: OTA wrapper ...` or `raw bin ...`. Then commit meta (Direction A) if enabled.
 * @return false if wrapped header invalid or payload exceeds slot cap (no flash change).
 */
bool service_erase_and_program_app(const uint8_t *buf, uint32_t image_size);

/** Log and jump to @c BOOT_APP_START_ADDRESS (legacy / debug; OTA path uses reset instead). */
void service_jump_to_application(void);

/** After successful OTA program + meta commit: reset CPU; next boot jumps via active_slot (no pending trial). */
void service_system_reset_after_ota(void);

const char *service_download_err_cstr(download_result_t dr);

#endif /* BOOT_SERVICE_H */
