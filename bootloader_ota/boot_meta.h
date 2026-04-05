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
#define BOOT_META_VERSION (1U)

/** Slot id for @c active_slot / @c pending_slot (phase 5+). */
#define BOOT_META_SLOT_A  (0U)
#define BOOT_META_SLOT_B  (1U)
#define BOOT_META_SLOT_NONE (0xFFU)

/**
 * @c ota_target_slot: next UART OTA programs this slot (0=A, 1=B).
 * @c BOOT_OTA_TARGET_USE_INACTIVE: ignore field; OTA targets inactive slot (legacy).
 */
#define BOOT_OTA_TARGET_USE_INACTIVE (0xFFU)

/**
 * Packed layout: @c update_flag at byte offset 0xFC (252) from page base = BOOT_UPDATE_FLAG_ADDR.
 * Total 256 bytes; rest of metadata page reserved for future fields.
 */
#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t active_slot;
    uint8_t pending_slot;
    uint8_t boot_attempts;
    uint8_t health_ok;
    uint32_t upgrade_state;
    uint8_t ota_target_slot;
    uint8_t reserved[0xFCU - 16U - 1U];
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
 */
void boot_meta_commit(const boot_meta_t *in);

#endif /* BOOT_META_H */
