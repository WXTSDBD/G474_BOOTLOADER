/**
 * @file ext_ota_layout.h
 * @brief External SPI-NOR layout for OTA slots (W25Qxx).
 *
 * Which slot receives the next download is decided in the bootloader (meta/policy),
 * not by the host — host only transfers payload bytes.
 *
 * Defaults: two slots, 1 MiB each (adjust EXT_OTA_SLOT_SIZE if needed).
 */
#ifndef EXT_OTA_LAYOUT_H
#define EXT_OTA_LAYOUT_H

#include <stdint.h>

#define EXT_OTA_SLOT_COUNT   (2U)

#define EXT_OTA_SLOT0_BASE   (0x00000000U)
#define EXT_OTA_SLOT1_BASE   (0x00100000U)

#define EXT_OTA_SLOT_SIZE    (0x00100000U)

/**
 * UART paged download writes to this external SPI-NOR slot (bootloader policy).
 * Host header @c slot field is ignored for destination; kept for wire compatibility.
 */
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
    default:
        return 0xFFFFFFFFU;
    }
}

#endif /* EXT_OTA_LAYOUT_H */
