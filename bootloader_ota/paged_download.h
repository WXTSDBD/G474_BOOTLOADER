/**
 * @file paged_download.h
 * @brief Paged UART OTA: 16 B header, sequential 512 B pages, END; programs target slot via FPT.
 */
#ifndef PAGED_DOWNLOAD_H
#define PAGED_DOWNLOAD_H

#include <stdint.h>

#include "download.h"

/** Distinct from @ref OTA_IMAGE_MAGIC; first bytes of paged session. */
#define OTA_PAGED_HDR_MAGIC (0x0FA470A2U)

#define OTA_PAGED_HDR_VERSION (1U)

/** Host sends this single byte after all data pages. */
#define OTA_PAGED_CMD_END (0xE5U)

/** MCU -> host: step accepted. */
#define OTA_PAGED_ACK (0x06U)

/** MCU -> host: step rejected (host may restart session). */
#define OTA_PAGED_NACK (0x15U)

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t slot; /**< 0 = A, 1 = B */
    uint8_t reserved0;
    uint32_t bin_len; /**< Raw application length (bytes); pages = ceil(bin_len/512). */
    uint32_t reserved1;
} ota_paged_hdr_t;
#pragma pack(pop)

typedef char ota_paged_hdr_size_chk[(sizeof(ota_paged_hdr_t) == 16U) ? 1 : -1];

/**
 * Full paged session: receive 16 B header -> erase -> ACK -> pages -> END.
 */
download_result_t download_paged_receive_and_program(uint8_t *page_buf, uint8_t *slot_out);

/**
 * Same as @ref download_paged_receive_and_program but first 4 bytes (LE magic) already consumed by probe;
 * MCU receives remaining 12 B of header then continues.
 */
download_result_t download_paged_receive_after_magic_prefix(const uint8_t magic_le4[4], uint8_t *page_buf,
                                                            uint8_t *slot_out);

#endif /* PAGED_DOWNLOAD_H */
