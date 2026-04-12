/*
 * download.c — 传统 UART 收长度与整包载荷。
 */
#include "download.h"
#include "boot_config.h"
#include "boot_log.h"

#include "stm32G4xx_hal.h"
#include "usart.h"

#include <stdint.h>

/* 阻塞接收 4 字节小端图像总长度；带重试，用于传统整包 UART 下载流程。 */
download_result_t download_uart_recv_le_size(uint32_t *size_out)
{
    uint8_t raw[4]; // 主机下发的 LE32 长度原始字节

    if (size_out == NULL) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    boot_log("wait for image size (4 bytes LE)...\r\n");

    uint8_t retry = (uint8_t)BOOT_DL_SIZE_RETRY_COUNT; // 剩余重试次数
    while (retry--) {
        if (HAL_UART_Receive(&huart3, raw, 4U, (uint32_t)BOOT_DL_SIZE_TIMEOUT_MS) == HAL_OK) {
            *size_out = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) | ((uint32_t)raw[2] << 16)
                        | ((uint32_t)raw[3] << 24);
            return DOWNLOAD_OK;
        }
        boot_log("size receive failed, retries left %u\r\n", (unsigned)retry);
    }

    if (HAL_UART_Receive(&huart3, raw, 4U, (uint32_t)BOOT_DL_SIZE_TIMEOUT_MS) != HAL_OK) {
        boot_log("size receive timeout\r\n");
        return DOWNLOAD_ERR_SIZE_TIMEOUT;
    }

    *size_out = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) | ((uint32_t)raw[2] << 16)
                | ((uint32_t)raw[3] << 24);
    return DOWNLOAD_OK;
}

/* 按块接收 UART 载荷到 buf，带简易进度条日志（单块最大 0xFFFF 以适配 HAL 参数类型）。 */
download_result_t download_uart_recv_payload(uint8_t *buf, uint32_t len)
{
    if (buf == NULL || len == 0U) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    boot_log("receiving %lu bytes...\r\n", (unsigned long)len);

    uint8_t prev_step = 0U; // 上一进度档（0..10），避免重复打印
    for (uint32_t offset = 0U; offset < len; ) {
        uint32_t chunk = len - offset; // 本次 HAL_UART_Receive 长度
        if (chunk > 0xFFFFU) {
            chunk = 0xFFFFU;
        }
        if (HAL_UART_Receive(&huart3, buf + offset, (uint16_t)chunk, (uint32_t)BOOT_DL_IMAGE_TIMEOUT_MS) != HAL_OK) {
            boot_log("image receive timeout at offset %lu (%u ms per chunk)\r\n", (unsigned long)offset,
                     (unsigned)BOOT_DL_IMAGE_TIMEOUT_MS);
            return DOWNLOAD_ERR_IMAGE_TIMEOUT;
        }
        offset += chunk;

        uint8_t step = (uint8_t)((offset * 10U) / len);
        if (offset < len && step > 9U) {
            step = 9U;
        }
        if (offset == len) {
            step = 10U;
        }
        if (step > prev_step) {
            prev_step = step;
            char bar[12];
            uint8_t f = step;
            for (uint8_t i = 0U; i < 10U; i++) {
                bar[i] = (i < f) ? (char)'#' : (char)'.';
            }
            bar[10] = (char)'\0';
            boot_log("recv [%s] %lu/%lu B\r\n", bar, (unsigned long)offset, (unsigned long)len);
        }
    }

    boot_log("recv complete\r\n");
    return DOWNLOAD_OK;
}

/* 先收长度再收完整镜像到 buf；校验长度不超过 RAM/槽上限。 */
download_result_t download_uart_recv_ota_image(uint8_t *buf, uint32_t *size_out)
{
    if (buf == NULL || size_out == NULL) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    download_result_t r = download_uart_recv_le_size(size_out);
    if (r != DOWNLOAD_OK) {
        return r;
    }

    boot_log("image size: %lu bytes\r\n", (unsigned long)*size_out);

    if (*size_out == 0U || *size_out > BOOT_MAX_BIN_SIZE || *size_out > BOOT_APP_SLOT_SIZE_MAX) {
        boot_log("invalid size (RAM max %u, slot max %lu)\r\n", (unsigned)BOOT_MAX_BIN_SIZE,
                 (unsigned long)BOOT_APP_SLOT_SIZE_MAX);
        return DOWNLOAD_ERR_SIZE_INVALID;
    }

    return download_uart_recv_payload(buf, *size_out);
}
