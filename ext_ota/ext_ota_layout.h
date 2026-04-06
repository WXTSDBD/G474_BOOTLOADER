/**
 * @file ext_ota_layout.h
 * @brief External SPI-NOR layout for OTA slots (W25Qxx).
 *
 * Which slot receives the next paged UART download is @c boot_meta_t.ext_ota_staging_cursor
 * (round-robin 0..N-1 after each successful END). Host paged header @c slot byte is ignored.
 *
 * Defaults: three slots, 1 MiB each (adjust EXT_OTA_SLOT_SIZE if needed).
 */
#ifndef EXT_OTA_LAYOUT_H
#define EXT_OTA_LAYOUT_H

#include <stdint.h>

#define EXT_OTA_SLOT_COUNT   (3U)

#define EXT_OTA_SLOT0_BASE   (0x00000000U)
#define EXT_OTA_SLOT1_BASE   (0x00100000U)
#define EXT_OTA_SLOT2_BASE   (0x00200000U)

#define EXT_OTA_SLOT_SIZE    (0x00100000U)

/* Persist KV area (does NOT participate in round-robin OTA slots). */
#define EXT_OTA_PERSIST_BASE (0x00300000U) /* "slot3" 1 MiB region reserved */
#define EXT_OTA_PERSIST_SIZE (0x00100000U)

/** @deprecated Fixed slot; paged OTA uses @ref boot_meta_t.ext_ota_staging_cursor. */
#ifndef EXT_OTA_PAGED_DEST_SLOT
#define EXT_OTA_PAGED_DEST_SLOT (0U)
#endif

static inline uint32_t ext_ota_slot_base(uint8_t slot_idx)
{
    switch (slot_idx) {
    case 0U:
        return EXT_OTA_SLOT0_BASE;
    case 1U:
        return EXT_OTA_SLOT1_BASE;
    case 2U:
        return EXT_OTA_SLOT2_BASE;
    default:
        return 0xFFFFFFFFU;
    }
}

#endif /* EXT_OTA_LAYOUT_H */
