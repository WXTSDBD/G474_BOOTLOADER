/**
 * @file download.h
 * @brief Transport layer: receive raw OTA image over UART (blocking HAL).
 */
#ifndef DOWNLOAD_H
#define DOWNLOAD_H

#include <stdint.h>

typedef enum {
    DOWNLOAD_OK = 0,
    DOWNLOAD_ERR_INVALID_ARG,
    DOWNLOAD_ERR_SIZE_TIMEOUT,
    DOWNLOAD_ERR_SIZE_INVALID,
    DOWNLOAD_ERR_IMAGE_TIMEOUT,
    /** Paged OTA: bad/magic header or timeout on header */
    DOWNLOAD_ERR_PAGED_HEADER,
    /** Paged OTA: data page receive failed */
    DOWNLOAD_ERR_PAGED_PAGE,
    /** Paged OTA: missing or wrong END byte after pages */
    DOWNLOAD_ERR_PAGED_END,
    /** Legacy OTA: image received but erase/program or meta failed */
    DOWNLOAD_ERR_OTA_FLASH_FAILED,
} download_result_t;

/** Receive 4 bytes (little-endian uint32_t image size) with retries; sets *size_out. */
download_result_t download_uart_recv_le_size(uint32_t *size_out);

/**
 * Receive exactly @p len bytes into @p buf (chunks if len > 65535 for HAL UART API).
 */
download_result_t download_uart_recv_payload(uint8_t *buf, uint32_t len);

/**
 * Full UART OTA pull: LE size field, validate against BOOT_MAX_BIN_SIZE, then payload into @p buf.
 * On success, *size_out is the image length.
 */
download_result_t download_uart_recv_ota_image(uint8_t *buf, uint32_t *size_out);

#endif /* DOWNLOAD_H */
