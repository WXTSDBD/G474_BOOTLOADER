/**
 * @file boot_meta.h
 * @brief Flash metadata (phase 3): single page at BOOT_METADATA_PAGE_START.
 *
 * @c update_flag sits at offset 0xFC within the page — same address as BOOT_UPDATE_FLAG_ADDR.
 */
#ifndef BOOT_META_H
#define BOOT_META_H

#include <stdint.h>
#include <stdbool.h>

#include "boot_layout.h"

/* update_flag offset 0xFC matches BOOT_UPDATE_FLAG_ADDR (BOOT_METADATA_PAGE_START + 0xFC) */

#define BOOT_META_MAGIC   (0xB007A51EU)
/** Bump invalidates old meta page content; defaults applied (cursor 0, empty history). */
#define BOOT_META_VERSION (3U)

/** @c active_slot: only @ref BOOT_META_SLOT_A is used (single internal app region). */
#define BOOT_META_SLOT_A  (0U)
/** Legacy id; normalized to A on load. */
#define BOOT_META_SLOT_B  (1U)
#define BOOT_META_SLOT_NONE (0xFFU)

/** Reserved; single-slot images always program slot A. */
#define BOOT_OTA_TARGET_USE_INACTIVE (0xFFU)

/** No pending external-SPI install. */
#define BOOT_EXT_UPGRADE_IDLE (0U)
/** Paged image stored on SPI NOR; bootloader will copy to internal slot on next boot. */
#define BOOT_EXT_UPGRADE_PENDING (0xE51A0001U)
/** SPI->internal install in progress (power-loss safe: never jump app in this state). */
#define BOOT_EXT_UPGRADE_INSTALLING (0xE51A0002U)

/**
 * Packed layout: @c update_flag at byte offset 0xFC (252) from page base = BOOT_UPDATE_FLAG_ADDR.
 * Total 256 bytes.
 */
#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t active_slot;   /**< Always 0 (A); legacy flash may hold 1 — bootloader normalizes to 0. */
    uint8_t pending_slot;  /**< Unused (always @ref BOOT_META_SLOT_NONE). */
    uint8_t boot_attempts;
    uint8_t health_ok;
    uint32_t upgrade_state;
    uint8_t ota_target_slot;
    uint32_t ext_staged_len; /**< Bytes on external SPI (full .ota); 0 if none. */
    uint8_t ext_staged_slot; /**< SPI slot index for pending install (0..2). */
    uint8_t ext_ota_staging_cursor; /**< Next SPI slot for paged UART OTA (round-robin). */
    uint8_t ext_ota_pad[3];
    uint32_t ext_slot_image_len[3]; /**< Last successful paged .ota length per SPI slot; 0 = none recorded. */
    uint8_t last_install_slot; /**< Source external SPI slot for last internal install; 0xFF=unknown/none. */
    uint8_t meta_pad0;
    uint8_t reserved[212];
    uint32_t update_flag;
} boot_meta_t;
#pragma pack(pop)

/**
 * Load metadata from flash. If @c magic / @c version do not match, fills @a out with defaults.
 * @return true if flash contents were valid, false if defaults were applied.
 */
bool boot_meta_load(boot_meta_t *out);

void boot_meta_default(boot_meta_t *out);

/** Log one-line summary (uses boot_log). @a valid_from_flash from boot_meta_load return value. */
void boot_meta_dump(const boot_meta_t *m, bool valid_from_flash);

/**
 * Erase metadata page and program @a in (256 bytes). Uses HAL program (not fpt_program_region).
 * @return false if erase or program failed.
 */
bool boot_meta_commit(const boot_meta_t *in);

#endif /* BOOT_META_H */
