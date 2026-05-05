/*
 * boot_config.h — Bootloader 协议与时限（STM32G4 OTA）。
 * 地址与槽边界见 boot_layout.h。
 */
#ifndef BOOT_CONFIG_H
#define BOOT_CONFIG_H

#include <stdint.h>
#include "boot_layout.h"

#define BOOT_UPDATE_FLAG_ADDR    (0x0800FCFCU)

#define BOOT_UPDATE_FLAG         (0xAA55AAAAU)

/* 传统整包 UART 最大镜像（字节）；分页+SPI 流式不依赖此 RAM 上限 */
#define BOOT_MAX_BIN_SIZE        (1024U * 64U)

#define BOOT_FLASH_REGION_START  (0x08000000U)
#define BOOT_FLASH_REGION_END    (0x08020000U) // 内部可编程区上界（不含）

#define BOOT_DL_SIZE_TIMEOUT_MS   (10000U)
#define BOOT_DL_SIZE_RETRY_COUNT  (3U)
#define BOOT_DL_IMAGE_TIMEOUT_MS    (30000U)

#ifndef BOOT_GOAL4_ENABLE
#define BOOT_GOAL4_ENABLE (1U)
#endif

#ifndef BOOT_MAX_BOOT_ATTEMPTS
#define BOOT_MAX_BOOT_ATTEMPTS (3U)
#endif

#ifndef BOOT_OTA_PAGED_STEP1
#define BOOT_OTA_PAGED_STEP1 (1U)
#endif

#define BOOT_OTA_PAGE_SIZE (512U)

#define BOOT_OTA_WORK_BUF_SIZE   (BOOT_OTA_PAGE_SIZE)

#ifndef BOOT_PAGED_CHUNK_TIMEOUT_MS
#define BOOT_PAGED_CHUNK_TIMEOUT_MS (30000U)
#endif

/* 1 = 详细 UART 日志（调试用）；0 = 默认精简（成功路径少打、错误仍全量） */
#ifndef BOOT_LOG_VERBOSE
#define BOOT_LOG_VERBOSE (0U)
#endif

#endif /* BOOT_CONFIG_H */
