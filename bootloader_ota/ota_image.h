/**
 * @file ota_image.h
 * @brief UART OTA image layout: optional 32-byte wrapper (phase 0/1) + raw application bin.
 *
 * On-wire: 4-byte LE total length (existing protocol) = sizeof(ota_image_header_t) + payload_size
 *          for wrapped images, or = raw bin length for legacy.
 *
 * Python struct.pack (little-endian) for same layout:
 *   '<I H B B I I 16s' = magic, hdr_version, target_slot, flags, payload_size, payload_crc32, reserved
 */
#ifndef OTA_IMAGE_H
#define OTA_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

/** Distinct from stack pointers and common patterns; do not use in raw bin first word. */
#define OTA_IMAGE_MAGIC (0x0FA470A1U)

#define OTA_IMAGE_HEADER_VERSION (1U)

/** Total header size on UART and in file. */
#define OTA_IMAGE_HEADER_SIZE (32U)

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint16_t hdr_version;
    uint8_t target_slot; /**< Must be 0 (slot A); single internal app region. */
    uint8_t flags;       /**< bit0: if set, payload_crc32 must match payload */
    uint32_t payload_size;
    uint32_t payload_crc32;
    uint8_t reserved[16];
} ota_image_header_t;
#pragma pack(pop)

typedef char ota_image_hdr_size_chk[(sizeof(ota_image_header_t) == OTA_IMAGE_HEADER_SIZE) ? 1 : -1];

/**
 * Classify buffer after UART receive.
 * - If magic matches: validate header; on success sets *wrapped=true, *target_slot, *payload, *payload_len.
 * - Else: *wrapped=false, *payload=buf, *payload_len=total_len (legacy raw bin).
 * @return false if magic matches but header invalid (abort programming).
 */
bool ota_image_resolve(const uint8_t *buf, uint32_t total_len, bool *wrapped_out, uint8_t *target_slot_out,
                       const uint8_t **payload_out, uint32_t *payload_len_out);

#endif /* OTA_IMAGE_H */
