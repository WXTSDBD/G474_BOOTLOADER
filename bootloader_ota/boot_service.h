/*
 * boot_service.h — Boot 编排：更新标志、UART OTA、单内部槽跳转、Goal4。
 * 函数行为说明见对应 .c 实现；此处仅列声明与调用约束（缓冲区尺寸等）。
 */
#ifndef BOOT_SERVICE_H
#define BOOT_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "boot_meta.h"
#include "download.h"

bool service_slot_id_valid(uint8_t slot_id);

uint32_t service_slot_base(uint8_t slot_id);

uint32_t service_slot_size(uint8_t slot_id);

void service_log_boot_banner(void);

void service_handle_reset_boot_decision(void);

/* work_buf、size_out：整包 UART 路径（当前已禁用，见 .c） */
download_result_t service_receive_ota_image(uint8_t *work_buf, uint32_t *size_out);

/* work_buf 至少 BOOT_OTA_PAGE_SIZE 字节 */
download_result_t service_receive_ota_paged_step1(uint8_t *work_buf);

/* work_buf 至少 BOOT_OTA_PAGE_SIZE；先 4 字节探测魔数或 LE 总长 */
download_result_t service_receive_ota_auto(uint8_t *work_buf);

/* buf：已收满的镜像；须为 .ota 封装（见 ota_image_resolve） */
bool service_erase_and_program_app(const uint8_t *buf, uint32_t image_size);

void service_jump_to_application(void);

void service_system_reset_after_ota(void);

/* dr：download_result_t 枚举值，返回静态英文短语（勿长期保存指针） */
const char *service_download_err_cstr(download_result_t dr);

#endif /* BOOT_SERVICE_H */
