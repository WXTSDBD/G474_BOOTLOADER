/**
 * @file boot_service.h
 * @brief Boot orchestration: update flag, UART OTA, single internal app slot, jump, Goal 4.
 */
#ifndef BOOT_SERVICE_H
#define BOOT_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "boot_meta.h"
#include "download.h"

/** @c slot_id: only @ref BOOT_META_SLOT_A (single internal app @ 0x08010000). */
bool service_slot_id_valid(uint8_t slot_id);

/** Flash base for slot A; @c 0 if invalid. */
uint32_t service_slot_base(uint8_t slot_id);

/** Max image bytes for slot A; @c 0 if invalid. */
uint32_t service_slot_size(uint8_t slot_id);

/** Log banner and VTOR after UART is ready. */
void service_log_boot_banner(void);

/**
 * If update flag is set: erase flag page. If no flag: ext SPI install if pending, else jump to app @ A,
 * vector-check, Goal4, then jump (blocks forever if jump returns). Otherwise log and return (UART OTA path).
 */
void service_handle_reset_boot_decision(void);

/** Full UART pull into @a work_buf; on success *size_out is image length. */
download_result_t service_receive_ota_image(uint8_t *work_buf, uint32_t *size_out);

/**
 * Paged OTA: @a work_buf must hold at least @ref BOOT_OTA_PAGE_SIZE bytes.
 * Receive+program external SPI via @ref download_paged_receive_and_program, then meta commit.
 */
download_result_t service_receive_ota_paged_step1(uint8_t *work_buf);

/**
 * Auto-detect: first 4 B LE == @ref OTA_PAGED_HDR_MAGIC -> paged (recv +12 B hdr); else legacy LE size + payload.
 * @a work_buf must fit @ref BOOT_OTA_PAGE_SIZE (paged OTA only; legacy UART disabled).
 */
download_result_t service_receive_ota_auto(uint8_t *work_buf);

/**
 * Parse @a buf: must be OTA-wrapped (.ota); programs payload only to internal slot A.
 * @return false if not wrapped or parse/CRC fails.
 */
bool service_erase_and_program_app(const uint8_t *buf, uint32_t image_size);

/** Log and jump to @c BOOT_APP_START_ADDRESS (legacy / debug; OTA path uses reset instead). */
void service_jump_to_application(void);

/** After successful OTA program + meta commit: reset CPU. */
void service_system_reset_after_ota(void);

const char *service_download_err_cstr(download_result_t dr);

#endif /* BOOT_SERVICE_H */
