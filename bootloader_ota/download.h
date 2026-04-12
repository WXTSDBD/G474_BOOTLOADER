/*
 * download.h — UART 传输层：阻塞 HAL 接收长度与载荷（传统整包流程）。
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
    DOWNLOAD_ERR_PAGED_HEADER,   // 分页头魔数/版本/长度非法或超时
    DOWNLOAD_ERR_PAGED_PAGE,     // 分页数据或页尾 CRC 超时/重试耗尽
    DOWNLOAD_ERR_PAGED_END,      // 结束字节缺失或非 OTA_PAGED_CMD_END
    DOWNLOAD_ERR_OTA_FLASH_FAILED, // 外部 SPI 或 meta 提交失败
} download_result_t;

/* size_out：输出 4 字节小端图像总长度 */
download_result_t download_uart_recv_le_size(uint32_t *size_out);

/* buf：接收缓冲；len：总字节数（HAL 单次≤65535 时内部分块） */
download_result_t download_uart_recv_payload(uint8_t *buf, uint32_t len);

/* buf：整图缓冲；成功时 *size_out 为图像长度（已校验上限） */
download_result_t download_uart_recv_ota_image(uint8_t *buf, uint32_t *size_out);

#endif /* DOWNLOAD_H */
