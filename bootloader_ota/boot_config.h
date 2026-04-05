/**
 * @file boot_config.h
 * @brief Bootloader protocol limits (STM32G4 OTA).
 *
 * Flash regions: boot_layout.h (single source for addresses).
 */
#ifndef BOOT_CONFIG_H
#define BOOT_CONFIG_H

#include <stdint.h>
#include "boot_layout.h"

/** Update-request flag word (inside metadata page; must not overlap programmed app bytes) */
#define BOOT_UPDATE_FLAG_ADDR    (0x0800FCFCU)

#define BOOT_UPDATE_FLAG         (0xAA55AAAAU)

/**
 * Legacy UART whole-image max (deprecated; paged + SPI stream install do not use this RAM size).
 * Kept for any remaining size checks in download.c stubs.
 */
#define BOOT_MAX_BIN_SIZE        (1024U * 64U)

/** Flash range allowed for FPT program/erase (bootloader + single app slot @ref BOOT_SLOT_A_START). */
#define BOOT_FLASH_REGION_START  (0x08000000U)
#define BOOT_FLASH_REGION_END    (0x08020000U) /* first address after internal app region */

/** UART download: timeouts (ms) and size-field receive retries */
#define BOOT_DL_SIZE_TIMEOUT_MS   (10000U)
#define BOOT_DL_SIZE_RETRY_COUNT  (3U)
#define BOOT_DL_IMAGE_TIMEOUT_MS    (30000U)

/**
 * Goal 4: boot attempt limit + APP health handshake (boot_meta_t.boot_attempts / health_ok).
 * If disabled, bootloader jumps to app whenever the vector is valid (legacy behavior).
 */
#ifndef BOOT_GOAL4_ENABLE
#define BOOT_GOAL4_ENABLE (1U)
#endif

/** Refuse jump when boot_attempts >= this (after APP failed to mark healthy). */
#ifndef BOOT_MAX_BOOT_ATTEMPTS
#define BOOT_MAX_BOOT_ATTEMPTS (3U)
#endif

/**
 * Reserved: boot_state uses @ref service_receive_ota_auto (paged magic vs legacy LE size on first 4 B).
 * Legacy macro kept for docs / external checks; no longer gates compile in boot_state.
 */
#ifndef BOOT_OTA_PAGED_STEP1
#define BOOT_OTA_PAGED_STEP1 (1U)
#endif

/** Logical page size on the wire (must match host script). */
#define BOOT_OTA_PAGE_SIZE (512U)

/** UART work buffer for paged OTA (one page). */
#define BOOT_OTA_WORK_BUF_SIZE   (BOOT_OTA_PAGE_SIZE)

/** Paged: per-chunk UART timeout (header / each 512 B / END). */
#ifndef BOOT_PAGED_CHUNK_TIMEOUT_MS
#define BOOT_PAGED_CHUNK_TIMEOUT_MS (30000U)
#endif

#endif /* BOOT_CONFIG_H */
