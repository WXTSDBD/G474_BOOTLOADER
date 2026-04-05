/**
 * @file boot_config.h
 * @brief Bootloader protocol limits (STM32F103).
 *
 * Flash regions: boot_layout.h + FLASH_LAYOUT.md (phase 0).
 */
#ifndef BOOT_CONFIG_H
#define BOOT_CONFIG_H

#include <stdint.h>
#include "boot_layout.h"

/** Update-request flag word (inside metadata page; must not overlap programmed app bytes) */
#define BOOT_UPDATE_FLAG_ADDR    (0x0800FCFCU)

#define BOOT_UPDATE_FLAG         (0xAA55AAAAU)

/**
 * RAM buffer for whole-image UART receive (current protocol).
 * Must be <= BOOT_APP_SLOT_SIZE_MAX and match F1_OTA/Core/Src/main.c received_bin[].
 * 16 KB on F103 (20 KB total SRAM — leave headroom for stack/HAL); flash slots 20 KB (boot_layout.h).
 */
#define BOOT_MAX_BIN_SIZE        (1024U * 16U)

/** Flash range checked by FPT */
#define BOOT_FLASH_REGION_START  (0x08000000U)
#define BOOT_FLASH_REGION_END    (0x08010000U)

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

/** Paged: per-chunk UART timeout (header / each 512 B / END). */
#ifndef BOOT_PAGED_CHUNK_TIMEOUT_MS
#define BOOT_PAGED_CHUNK_TIMEOUT_MS (30000U)
#endif

#endif /* BOOT_CONFIG_H */
