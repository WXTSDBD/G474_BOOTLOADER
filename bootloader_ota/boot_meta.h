/*
 * boot_meta.h — 片内 Flash 元数据（单页，phase3）。
 * update_flag 在结构体内偏移 0xFC，与 BOOT_UPDATE_FLAG_ADDR（页基+0xFC）一致。
 */
#ifndef BOOT_META_H
#define BOOT_META_H

#include <stdint.h>
#include <stdbool.h>

#include "boot_layout.h"

/* update_flag 偏移 0xFC 与 BOOT_UPDATE_FLAG_ADDR 对齐 */

#define BOOT_META_MAGIC   (0xB007A51EU)
#define BOOT_META_VERSION (3U) // 递增则旧页内容作废，加载时走默认并重建游标等

#define BOOT_META_SLOT_A  (0U)
#define BOOT_META_SLOT_B  (1U) // 遗留；加载时归一为 A
#define BOOT_META_SLOT_NONE (0xFFU)

#define BOOT_OTA_TARGET_USE_INACTIVE (0xFFU)

#define BOOT_EXT_UPGRADE_IDLE (0U)
#define BOOT_EXT_UPGRADE_PENDING (0xE51A0001U)
#define BOOT_EXT_UPGRADE_INSTALLING (0xE51A0002U)

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t active_slot;   // 单槽工程恒为 A(0)；Flash 中曾为 B 时加载归一
    uint8_t pending_slot;  // 未使用，恒为 NONE
    uint8_t boot_attempts;
    uint8_t health_ok;
    uint32_t upgrade_state;
    uint8_t ota_target_slot;
    uint32_t ext_staged_len; // 外部 SPI 上待装完整 .ota 字节数；0 表示无
    uint8_t ext_staged_slot; // 待装数据所在 SPI 槽 0..N-1
    uint8_t ext_ota_staging_cursor; // 下次分页 UART 写入的目标 SPI 槽（轮转）
    uint8_t ext_ota_pad[3];
    uint32_t ext_slot_image_len[3]; // 各槽已知的完整 .ota 长度；0 未知/空
    uint8_t last_install_slot; // 上次成功装入片内的源 SPI 槽；0xFF 无
    uint8_t meta_pad0;
    uint8_t reserved[212];
    uint32_t update_flag;
} boot_meta_t;
#pragma pack(pop)

/* out：输出；返回 true 表示 Flash 中 magic/version 合法，false 表示已填默认并可能保留 update_flag */
bool boot_meta_load(boot_meta_t *out);

void boot_meta_default(boot_meta_t *out);

/* valid_from_flash：与 boot_meta_load 返回值一致，仅影响打印文案 */
void boot_meta_dump(const boot_meta_t *m, bool valid_from_flash);

/* in：256B 对齐内容；内部擦页后按 doubleword 编程 */
bool boot_meta_commit(const boot_meta_t *in);

#endif /* BOOT_META_H */
