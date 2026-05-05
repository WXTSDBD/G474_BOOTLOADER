/*
 * boot_service.c — 启动决策、UART/外部 SPI OTA、片内编程与 Goal4。
 */
#include "boot_service.h"
#include "board_led.h"
#include "boot_config.h"
#include "uart_log.h"
#include "product_config.h"
#include "boot_meta.h"
#include "boot_state.h"
#include "cpu_boot.h"
#include "download.h"
#include "ext_ota_layout.h"
#include "ext_ota_storage.h"
#include "crc.h"
#include "fpt.h"
#include "ota_image.h"
#include "paged_download.h"
#include "w25qxx.h"

#include "stm32g4xx_hal.h"
#include "usart.h"
#include "stm32g4xx_hal_flash.h"
#include "stm32g4xx_hal_flash_ex.h"

#include <string.h>
#include <stdarg.h>

bool service_slot_id_valid(uint8_t slot_id);
static bool service_ota_commit_after_install(void);
static void service_ext_ota_log_slot_inventory(const boot_meta_t *meta);
static void service_ext_ota_integrity_scan_and_rebuild_meta(boot_meta_t *meta, bool meta_ok);
static bool service_goal4_try_rollback_from_spi_history(const boot_meta_t *meta);

/* SPI 流式安装时按片读入的缓冲（大小为 BOOT_OTA_PAGE_SIZE，避免整包镜像进 RAM）。 */
static uint8_t s_install_chunk[BOOT_OTA_PAGE_SIZE];

/* ---- External persist KV (slot3) ---- */
#define EXT_PERSIST_MAGIC      (0x50455253UL) /* 'PERS' */
#define EXT_PERSIST_VERSION    (1U)
#define EXT_PERSIST_REC_SIZE   (64U)
#define EXT_PERSIST_SECTOR_SZ  (4096U)
#define EXT_PERSIST_A_ADDR     (EXT_OTA_PERSIST_BASE + 0U)
#define EXT_PERSIST_B_ADDR     (EXT_OTA_PERSIST_BASE + EXT_PERSIST_SECTOR_SZ)

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved0;
    uint32_t seq;
    uint8_t last_good_slot; /* 0..2, 0xFF=none */
    uint8_t reserved1[3];
    uint32_t last_good_total_len; /* full .ota length */
    uint32_t last_good_payload_crc32;
    uint8_t reserved2[EXT_PERSIST_REC_SIZE - 4U - 2U - 2U - 4U - 1U - 3U - 4U - 4U - 4U];
    uint32_t self_crc32; /* CRC of bytes [0..EXT_PERSIST_REC_SIZE-5] */
} ext_persist_rec_t;

typedef char ext_persist_sz_chk[(sizeof(ext_persist_rec_t) == EXT_PERSIST_REC_SIZE) ? 1 : -1];

/* ---- Error codes (0xCCRR: class/reason) ---- */
#define BOOT_ERR(cls, reason, fmt, ...) \
    boot_log("[err] code=0x%02X%02X " fmt, (unsigned)(cls), (unsigned)(reason), ##__VA_ARGS__)

/* 对任意长度缓冲区计算硬件 CRC32（非对齐时拷贝到临时缓冲再喂给 CRC）。 */
static uint32_t crc32_hw_buf(const uint8_t *p, uint32_t len)
{
    if (p == NULL || len == 0U) {
        return 0U;
    }
    __HAL_CRC_DR_RESET(&hcrc);
    uintptr_t a = (uintptr_t)(const void *)p; // 缓冲区地址，用于判断是否 4 字节对齐
    if ((a & 3U) != 0U || (len & 3U) != 0U) {
        uint32_t tmp[(EXT_PERSIST_REC_SIZE + 3U) / 4U]; // 对齐用的临时字缓冲
        memset(tmp, 0, sizeof(tmp));
        memcpy(tmp, p, len);
        (void)HAL_CRC_Accumulate(&hcrc, tmp, len);
    } else {
        (void)HAL_CRC_Accumulate(&hcrc, (uint32_t *)(const void *)p, len);
    }
    return hcrc.Instance->DR;
}

/* 从外部 Flash 绝对地址读一条 persist 记录并校验 magic/version/自校验 CRC。 */
static bool ext_persist_read_one(uint32_t abs_addr, ext_persist_rec_t *out)
{
    if (out == NULL) {
        return false;
    }
    if (!ExtOtaStorage_ReadAbs(&hflash, abs_addr, (uint8_t *)out, sizeof(*out))) {
        return false;
    }
    if (out->magic != EXT_PERSIST_MAGIC || out->version != EXT_PERSIST_VERSION) {
        return false;
    }
    uint32_t c = crc32_hw_buf((const uint8_t *)out, (uint32_t)(sizeof(*out) - 4U));
    return (c == out->self_crc32);
}

/* 双副本 A/B 中取序号更大的一条作为当前有效 persist（用于记录上次安装成功的外部槽）。 */
static bool ext_persist_load(ext_persist_rec_t *best_out)
{
    if (best_out == NULL) {
        return false;
    }
    ext_persist_rec_t a, b;
    bool a_ok = ext_persist_read_one(EXT_PERSIST_A_ADDR, &a);
    bool b_ok = ext_persist_read_one(EXT_PERSIST_B_ADDR, &b);
    if (!a_ok && !b_ok) {
        memset(best_out, 0, sizeof(*best_out));
        best_out->magic = EXT_PERSIST_MAGIC;
        best_out->version = EXT_PERSIST_VERSION;
        best_out->last_good_slot = 0xFFU;
        return false;
    }
    if (a_ok && (!b_ok || a.seq >= b.seq)) {
        *best_out = a;
        return true;
    }
    *best_out = b;
    return true;
}

/* 写入下一轮扇区（A/B 交替），记录 last_good 槽与镜像长度、payload CRC。 */
static bool ext_persist_store(uint8_t last_good_slot, uint32_t total_len, uint32_t payload_crc32)
{
    ext_persist_rec_t cur;
    (void)ext_persist_load(&cur);

    uint32_t next_addr = ((cur.seq & 1U) == 0U) ? EXT_PERSIST_B_ADDR : EXT_PERSIST_A_ADDR; // 双副本轮转目标扇区
    ext_persist_rec_t w;
    memset(&w, 0, sizeof(w));
    w.magic = EXT_PERSIST_MAGIC;
    w.version = EXT_PERSIST_VERSION;
    w.seq = cur.seq + 1U;
    w.last_good_slot = last_good_slot;
    w.last_good_total_len = total_len;
    w.last_good_payload_crc32 = payload_crc32;
    w.self_crc32 = crc32_hw_buf((const uint8_t *)&w, (uint32_t)(sizeof(w) - 4U));

    (void)ExtOtaStorage_EraseAbsSector(&hflash, next_addr);
    if (!ExtOtaStorage_WriteAbs(&hflash, next_addr, (const uint8_t *)&w, sizeof(w))) {
        return false;
    }
    return true;
}

/* 从外部 SPI 槽位按偏移流式读入并累加 CRC32，供安装前与 OTA 头中 payload_crc 比对。 */
static uint32_t ext_ota_crc32_hw_stream(uint8_t spi_slot, uint32_t spi_off, uint32_t len)
{
    __HAL_CRC_DR_RESET(&hcrc);
    uint32_t pos = 0U; // 已在流中处理的字节数
    while (pos < len) {
        uint32_t n = len - pos;
        if (n > BOOT_OTA_PAGE_SIZE) {
            n = BOOT_OTA_PAGE_SIZE;
        }
        if (!ExtOtaStorage_Read(&hflash, spi_slot, spi_off + pos, s_install_chunk, n)) {
            return 0U;
        }
        uintptr_t a = (uintptr_t)(const void *)s_install_chunk;
        if ((a & 3U) != 0U) {
            uint32_t tmp[BOOT_OTA_PAGE_SIZE / 4U];
            memset(tmp, 0, sizeof(tmp));
            memcpy(tmp, s_install_chunk, n);
            (void)HAL_CRC_Accumulate(&hcrc, tmp, n);
        } else {
            (void)HAL_CRC_Accumulate(&hcrc, (uint32_t *)(const void *)s_install_chunk, n);
        }
        pos += n;
    }
    /* 当前 CRC 外设未做输出反转，DR 即为标准 CRC32 结果。 */
    return hcrc.Instance->DR;
}

/* 校验 SPI 上 staged 数据是否为完整 .ota（32B OTA 头 + payload）；头字段合法则输出 payload 偏移与长度。
 * 此处不做 payload CRC 计算，CRC 在 service_ext_ota_try_install_from_spi 中按 flags 执行。 */
static bool ext_ota_spi_probe_layout(uint8_t spi_slot, uint32_t staged_total, uint32_t *spi_payload_off_out,
                                     uint32_t *payload_len_out)
{
    uint8_t hdr[OTA_IMAGE_HEADER_SIZE]; // 从 SPI 偏移 0 读出的 OTA 头

    if (staged_total < OTA_IMAGE_HEADER_SIZE || staged_total > EXT_OTA_SLOT_SIZE) {
        boot_log("[ext_ota] stream: staged len %lu invalid (need %u..%lu for full .ota)\r\n",
                 (unsigned long)staged_total, (unsigned)OTA_IMAGE_HEADER_SIZE, (unsigned long)EXT_OTA_SLOT_SIZE);
        return false;
    }

    if (!ExtOtaStorage_Read(&hflash, spi_slot, 0U, hdr, OTA_IMAGE_HEADER_SIZE)) {
        boot_log("[ext_ota] stream: SPI read header FAIL\r\n");
        return false;
    }

    const ota_image_header_t *h = (const ota_image_header_t *)(const void *)hdr;
    if (h->magic != OTA_IMAGE_MAGIC) {
        boot_log("[ext_ota] stream: not OTA-wrapped (need full .ota from pack_ota.py on SPI offset 0)\r\n");
        return false;
    }

    if (h->hdr_version != OTA_IMAGE_HEADER_VERSION) {
        boot_log("[ext_ota] stream: bad OTA hdr_version\r\n");
        return false;
    }
    if (h->target_slot != BOOT_META_SLOT_A) {
        boot_log("[ext_ota] stream: OTA target_slot must be 0 (A)\r\n");
        return false;
    }
    if (h->payload_size == 0U || OTA_IMAGE_HEADER_SIZE + h->payload_size > staged_total) {
        boot_log("[ext_ota] stream: bad payload_size vs staged %lu\r\n", (unsigned long)staged_total);
        return false;
    }
    if (h->payload_size > BOOT_SLOT_A_SIZE) {
        boot_log("[ext_ota] stream: payload %lu B > internal app cap %lu\r\n", (unsigned long)h->payload_size,
                 (unsigned long)BOOT_SLOT_A_SIZE);
        return false;
    }
    /* payload CRC 在安装函数中根据 OTA flags bit0 决定是否校验。 */

    *spi_payload_off_out = OTA_IMAGE_HEADER_SIZE;
    *payload_len_out = h->payload_size;
    boot_log_v("[ext_ota] stream: OTA payload %lu B -> 0x%08lX\r\n", (unsigned long)*payload_len_out,
               (unsigned long)BOOT_SLOT_A_START);
    return true;
}

/* 将外部 SPI 上已 staging 的完整 .ota 按页流式写入片内槽 A，成功后清除 meta 中的外部 pending 并更新 persist。 */
static bool service_ext_ota_try_install_from_spi(const boot_meta_t *pending)
{
    if (pending->ext_staged_len == 0U || pending->ext_staged_len > EXT_OTA_SLOT_SIZE) {
        boot_log("[ext_ota] install: bad staged len %lu\r\n", (unsigned long)pending->ext_staged_len);
        return false;
    }
    if (pending->ext_staged_slot >= EXT_OTA_SLOT_COUNT) {
        return false;
    }

    uint32_t spi_off = 0U; // SPI 上 payload 相对槽基的字节偏移（probe 成功后为 OTA_IMAGE_HEADER_SIZE）
    uint32_t payload_len = 0U; // .ota 内固件 payload 长度（不含 32B 头）

    if (!ext_ota_spi_probe_layout(pending->ext_staged_slot, pending->ext_staged_len, &spi_off, &payload_len)) {
        boot_log("[ext_ota] install: layout probe FAILED\r\n");
        return false;
    }

    /* Read header to get CRC policy/value. */
    ota_image_header_t hdr;
    if (!ExtOtaStorage_Read(&hflash, pending->ext_staged_slot, 0U, (uint8_t *)&hdr, OTA_IMAGE_HEADER_SIZE)) {
        boot_log("[ext_ota] install: SPI read header FAIL\r\n");
        return false;
    }
    if (hdr.magic != OTA_IMAGE_MAGIC) {
        boot_log("[ext_ota] install: header magic mismatch\r\n");
        return false;
    }

    if ((hdr.flags & 1U) != 0U) {
        boot_log_v("[ext_ota] crc: verify payload len=%lu...\r\n", (unsigned long)payload_len);
        uint32_t c = ext_ota_crc32_hw_stream(pending->ext_staged_slot, OTA_IMAGE_HEADER_SIZE, payload_len);
        if (c == 0U && hdr.payload_crc32 != 0U) {
            boot_log("[ext_ota] crc: calc FAIL (SPI read)\r\n");
            return false;
        }
        if (c != hdr.payload_crc32) {
            boot_log("[ext_ota] crc: MISMATCH calc=0x%08lX hdr=0x%08lX\r\n", (unsigned long)c,
                     (unsigned long)hdr.payload_crc32);
            return false;
        }
        boot_log("[ext_ota] crc: OK 0x%08lX\r\n", (unsigned long)c);
    } else {
        boot_log_v("[ext_ota] crc: skipped (flag off)\r\n");
    }

    uint32_t dst = BOOT_SLOT_A_START;
    uint32_t cap = BOOT_SLOT_A_SIZE;

    if (payload_len > cap) {
        boot_log("[ext_ota] install: payload %lu B > cap %lu\r\n", (unsigned long)payload_len,
                 (unsigned long)cap);
        return false;
    }

    boot_log_v("[ext_ota] stream: erase+prog dst=0x%08lX len=%lu chunk=%u\r\n", (unsigned long)dst,
                 (unsigned long)payload_len, (unsigned)BOOT_OTA_PAGE_SIZE);
    BoardLed_SetMode(BOARD_LED_MODE_OTA_FLASHING);
    if (fpt_erase_range(dst, payload_len) != FPT_OK) {
        boot_log("[ext_ota] stream: erase range FAIL\r\n");
        return false;
    }

    for (uint32_t pos = 0U; pos < payload_len; ) {
        uint32_t n = payload_len - pos;
        if (n > BOOT_OTA_PAGE_SIZE) {
            n = BOOT_OTA_PAGE_SIZE;
        }
        if (!ExtOtaStorage_Read(&hflash, pending->ext_staged_slot, spi_off + pos, s_install_chunk, n)) {
            boot_log("[ext_ota] stream: SPI read @%lu FAIL\r\n", (unsigned long)pos);
            return false;
        }
        if (fpt_program_region(s_install_chunk, dst + pos, n) != FPT_OK) {
            boot_log("[ext_ota] stream: internal program FAIL @ offset %lu\r\n", (unsigned long)pos);
            return false;
        }
        pos += n;
        if ((pos % (BOOT_OTA_PAGE_SIZE * 8U)) == 0U || pos == payload_len) {
            boot_log_v("[ext_ota] stream: prog %lu / %lu B\r\n", (unsigned long)pos, (unsigned long)payload_len);
        }
    }

    boot_log_v("[ext_ota] stream: internal flash program done\r\n");
    if (!service_ota_commit_after_install()) {
        boot_log("[ext_ota] meta: commit after install FAIL\r\n");
        return false;
    }

    /* last_good := last successfully installed external slot (integrity already verified). */
    {
        uint8_t s = pending->ext_staged_slot;
        uint32_t total = pending->ext_staged_len;
        uint32_t pcrc = hdr.payload_crc32;
        ext_persist_rec_t pr;
        bool pr_ok = ext_persist_load(&pr);
        bool same = pr_ok && pr.last_good_slot == s && pr.last_good_total_len == total
                    && pr.last_good_payload_crc32 == pcrc;
        if (!same) {
            boot_log_v("[ext_ota] persist: set last_good=slot%u (len=%lu crc=0x%08lX)\r\n", (unsigned)s,
                       (unsigned long)total, (unsigned long)pcrc);
            if (!ext_persist_store(s, total, pcrc)) {
                boot_log("[ext_ota] persist: store FAIL\r\n");
            }
        }
    }

    boot_meta_t m;
    (void)boot_meta_load(&m);
    m.upgrade_state = BOOT_EXT_UPGRADE_IDLE;
    m.ext_staged_len = 0U;
    m.ext_staged_slot = 0U;
    m.last_install_slot = pending->ext_staged_slot;
    if (!boot_meta_commit(&m)) {
        boot_log("[ext_ota] install: final meta commit FAIL\r\n");
        return false;
    }
    boot_log("[ext_ota] install: SUCCESS (stream), SPI pending cleared\r\n");
    return true;
}

/* 单槽 APP：仅检查 BOOT_SLOT_A_START 向量合法则给出跳转基址，否则 *jump_base_out=0。 */
static void service_pick_boot_base(const boot_meta_t *meta, uint32_t *jump_base_out)
{
    (void)meta;

    if (jump_base_out == NULL) {
        return;
    }
    *jump_base_out = 0U;

    uint32_t ab = BOOT_SLOT_A_START;
    if (cpu_boot_is_app_vector_valid(ab)) {
        *jump_base_out = ab;
        boot_log_v("[boot] jump app base=0x%08lX\r\n", (unsigned long)ab);
    } else {
        boot_log("[boot] no valid vector at 0x%08lX\r\n", (unsigned long)ab);
    }
}

/* 本工程仅片内槽 A 有效，其余槽 ID 视为非法。 */
bool service_slot_id_valid(uint8_t slot_id)
{
    return (slot_id == BOOT_META_SLOT_A) ? true : false;
}

/* 返回片内槽起始地址；仅 A 有效，其它返回 0。 */
uint32_t service_slot_base(uint8_t slot_id)
{
    if (slot_id == BOOT_META_SLOT_A) {
        return BOOT_SLOT_A_START;
    }
    return 0U;
}

/* 返回片内槽容量；仅 A 有效，其它返回 0。 */
uint32_t service_slot_size(uint8_t slot_id)
{
    if (slot_id == BOOT_META_SLOT_A) {
        return BOOT_SLOT_A_SIZE;
    }
    return 0U;
}

/* 上电打印产品/版本与布局，加载 meta、外部槽完整性扫描、persist 与 SPI 槽清单。 */
void service_log_boot_banner(void)
{
    boot_log_v("%s\r\n", PRODUCT_BL_BEE_LINE0);
    boot_log_v("%s\r\n", PRODUCT_BL_BEE_LINE1);
    boot_log_v("%s\r\n", PRODUCT_BL_BEE_LINE2);
    boot_log_v("%s\r\n", PRODUCT_BL_BEE_LINE3);
    boot_log_v("%s\r\n", PRODUCT_BL_BEE_LINE4);
    boot_log("[bl] %s\r\n", PRODUCT_BL_VERSION_STRING);

    boot_log("bootloader start\r\n");
    boot_log_v("VTOR (early): 0x%lX\r\n", (unsigned long)SCB->VTOR);
    boot_log_v("phase0 layout: internal app max %lu B, metadata page 0x%08lX\r\n",
               (unsigned long)BOOT_APP_SLOT_SIZE_MAX, (unsigned long)BOOT_METADATA_PAGE_START);
    boot_log_v("[slot] app 0x%08lX %lu B (SPI holds full .ota; stream install strips 32 B hdr)\r\n",
               (unsigned long)BOOT_SLOT_A_START, (unsigned long)BOOT_SLOT_A_SIZE);

    boot_meta_t meta;
    bool meta_ok = boot_meta_load(&meta);
    boot_meta_dump(&meta, meta_ok);
    service_ext_ota_integrity_scan_and_rebuild_meta(&meta, meta_ok);

    ext_persist_rec_t pr;
    bool pr_ok = ext_persist_load(&pr);
    boot_log("[ext_ota] persist: seq=%lu slot=%u len=%lu crc=0x%08lX (%s)\r\n", (unsigned long)pr.seq,
             (unsigned)pr.last_good_slot, (unsigned long)pr.last_good_total_len,
             (unsigned long)pr.last_good_payload_crc32, pr_ok ? "ok" : "none");
    service_ext_ota_log_slot_inventory(&meta);
}

/* 扫描各外部 SPI 槽：要求合法 OTA 头且 flags 要求 CRC 时 payload CRC 必须匹配，并刷新 meta 中各槽“已知全长”。 */
static void service_ext_ota_integrity_scan_and_rebuild_meta(boot_meta_t *meta, bool meta_ok)
{
    if (meta == NULL) {
        return;
    }

    boot_log_v("[ext_ota] integrity: scan %u slots (hdr + CRC required)\r\n", (unsigned)EXT_OTA_SLOT_COUNT);

    boot_meta_t rebuilt = *meta;
    bool changed = (!meta_ok); // Flash 中 meta 无效时强制重建
    uint32_t crc_ok_slots = 0U;

    for (uint8_t s = 0U; s < (uint8_t)EXT_OTA_SLOT_COUNT && s < 3U; s++) {
        uint8_t hdr_buf[OTA_IMAGE_HEADER_SIZE];
        if (!ExtOtaStorage_Read(&hflash, s, 0U, hdr_buf, OTA_IMAGE_HEADER_SIZE)) {
            boot_log("[ext_ota] integrity: slot%u HDR read FAIL -> treat EMPTY\r\n", (unsigned)s);
            if (rebuilt.ext_slot_image_len[s] != 0U) {
                rebuilt.ext_slot_image_len[s] = 0U;
                changed = true;
            }
            continue;
        }

        const ota_image_header_t *h = (const ota_image_header_t *)(const void *)hdr_buf;
        if (h->magic != OTA_IMAGE_MAGIC || h->hdr_version != OTA_IMAGE_HEADER_VERSION || h->target_slot != 0U) {
            boot_log_v("[ext_ota] integrity: slot%u no valid OTA header -> EMPTY\r\n", (unsigned)s);
            if (rebuilt.ext_slot_image_len[s] != 0U) {
                rebuilt.ext_slot_image_len[s] = 0U;
                changed = true;
            }
            continue;
        }

        if (h->payload_size == 0U || (OTA_IMAGE_HEADER_SIZE + h->payload_size) > EXT_OTA_SLOT_SIZE) {
            boot_log("[ext_ota] integrity: slot%u bad payload_size %lu -> INVALID (treat EMPTY)\r\n", (unsigned)s,
                     (unsigned long)h->payload_size);
            if (rebuilt.ext_slot_image_len[s] != 0U) {
                rebuilt.ext_slot_image_len[s] = 0U;
                changed = true;
            }
            continue;
        }

        uint32_t total_len = OTA_IMAGE_HEADER_SIZE + h->payload_size;
        if ((h->flags & 1U) == 0U) {
            boot_log("[ext_ota] integrity: slot%u OTA len=%lu CRC flag off -> INVALID (policy requires CRC)\r\n",
                     (unsigned)s, (unsigned long)total_len);
            if (rebuilt.ext_slot_image_len[s] != 0U) {
                rebuilt.ext_slot_image_len[s] = 0U;
                changed = true;
            }
            continue;
        }

        uint32_t crc_calc = ext_ota_crc32_hw_stream(s, OTA_IMAGE_HEADER_SIZE, h->payload_size);
        bool crc_ok = true;
        if (crc_calc == 0U && h->payload_crc32 != 0U) {
            crc_ok = false;
        } else if (crc_calc != h->payload_crc32) {
            crc_ok = false;
        }
        boot_log_v("[ext_ota] integrity: slot%u OTA len=%lu CRC %s (calc=0x%08lX hdr=0x%08lX)\r\n",
                     (unsigned)s, (unsigned long)total_len, crc_ok ? "OK" : "MISMATCH", (unsigned long)crc_calc,
                     (unsigned long)h->payload_crc32);
        if (crc_ok) {
            crc_ok_slots++;
        }

        if (!crc_ok) {
            boot_log("[ext_ota] integrity: slot%u CRC FAIL len=%lu calc=0x%08lX hdr=0x%08lX\r\n", (unsigned)s,
                     (unsigned long)total_len, (unsigned long)crc_calc, (unsigned long)h->payload_crc32);
            /* Treat CRC-bad images as empty for selection/rollback. */
            if (rebuilt.ext_slot_image_len[s] != 0U) {
                rebuilt.ext_slot_image_len[s] = 0U;
                changed = true;
            }
            continue;
        }

        if (rebuilt.ext_slot_image_len[s] != total_len) {
            rebuilt.ext_slot_image_len[s] = total_len;
            changed = true;
        }
    }

    /* Paged UART destination is ext_ota_staging_cursor only (advanced on successful download).
     * Only clamp invalid values here — do not redirect cursor to "first empty" slot. */
    if (rebuilt.ext_ota_staging_cursor >= (uint8_t)EXT_OTA_SLOT_COUNT) {
        rebuilt.ext_ota_staging_cursor = 0U;
        changed = true;
    }

    boot_log("[ext_ota] integrity: %lu/%u slots CRC OK (next_paged=%u)%s\r\n", (unsigned long)crc_ok_slots,
             (unsigned)EXT_OTA_SLOT_COUNT, (unsigned)rebuilt.ext_ota_staging_cursor,
             changed ? " -> meta commit" : "");

    if (changed) {
        if (!boot_meta_commit(&rebuilt)) {
            boot_log("[ext_ota] integrity: meta commit FAIL\r\n");
        } else {
            *meta = rebuilt;
        }
    }
}

/* 打印各外部槽绝对基址、OTA 头摘要及 meta 中记录的历史长度。 */
static void service_ext_ota_log_slot_inventory(const boot_meta_t *meta)
{
    boot_log_v("[ext_ota] SPI inventory: %u slots x %lu B; paged writes round-robin\r\n",
               (unsigned)EXT_OTA_SLOT_COUNT, (unsigned long)EXT_OTA_SLOT_SIZE);
    for (uint8_t s = 0U; s < (uint8_t)EXT_OTA_SLOT_COUNT; s++) {
        uint32_t abs0 = ext_ota_slot_base(s);
        if (abs0 == 0xFFFFFFFFU) {
            boot_log_v("[ext_ota]  slot%u: invalid base\r\n", (unsigned)s);
            continue;
        }
        uint8_t hdr[OTA_IMAGE_HEADER_SIZE];
        if (!ExtOtaStorage_Read(&hflash, s, 0U, hdr, OTA_IMAGE_HEADER_SIZE)) {
            boot_log_v("[ext_ota]  slot%u abs=0x%08lX: read hdr FAIL\r\n", (unsigned)s, (unsigned long)abs0);
            continue;
        }
        const ota_image_header_t *h = (const ota_image_header_t *)(const void *)hdr;
        uint32_t hist = 0U;
        if (meta != NULL && s < 3U) {
            hist = meta->ext_slot_image_len[s];
        }
        if (h->magic != OTA_IMAGE_MAGIC) {
            boot_log_v("[ext_ota]  slot%u abs=0x%08lX: no OTA (meta_hist=%lu)\r\n", (unsigned)s,
                       (unsigned long)abs0, (unsigned long)hist);
            continue;
        }
        boot_log_v(
            "[ext_ota]  slot%u abs=0x%08lX: OTA hdr_v=%u ota_tgt=%u fl=0x%02X psz=%lu crc=0x%08lX meta_hist=%lu\r\n",
            (unsigned)s, (unsigned long)abs0, (unsigned)h->hdr_version, (unsigned)h->target_slot,
            (unsigned)h->flags, (unsigned long)h->payload_size, (unsigned long)h->payload_crc32,
            (unsigned long)hist);
    }
    if (meta != NULL) {
        boot_log_v("[ext_ota]  next_paged_dest_slot=%u\r\n", (unsigned)meta->ext_ota_staging_cursor);
    }
}

/* Goal4：内部向量无效且达最大启动次数时，按历史顺序尝试从外部 SPI 槽恢复（写入片内 A）。
 * cursor=ext_ota_staging_cursor 表示“下一次 paged 下载要写”的槽；则上一槽 (cursor+COUNT-1)%COUNT 为最近一次写完的槽。
 * 尝试顺序：s_prev=(cursor+1)%N，s_older=cursor，s_newest=(cursor+N-1)%N（与三槽轮转语义一致）。 */
static bool service_goal4_try_rollback_from_spi_history(const boot_meta_t *meta)
{
    if (meta == NULL) {
        return false;
    }
    if (EXT_OTA_SLOT_COUNT < 2U) {
        return false;
    }

    uint8_t cursor = meta->ext_ota_staging_cursor;
    if (cursor >= (uint8_t)EXT_OTA_SLOT_COUNT) {
        cursor = 0U;
    }

    /* 三槽时：s_prev=(cursor+1)%3，s_older=cursor，s_newest=(cursor+2)%3，等价于 (cursor-1) mod 3。 */
    uint8_t s_prev = (uint8_t)(((uint32_t)cursor + 1U) % (uint32_t)EXT_OTA_SLOT_COUNT);
    uint8_t s_older = cursor;
    uint8_t s_newest = (uint8_t)(((uint32_t)cursor + (uint32_t)EXT_OTA_SLOT_COUNT - 1U) % (uint32_t)EXT_OTA_SLOT_COUNT);

    const uint8_t order[3] = { s_prev, s_older, s_newest };
    const char *name[3] = { "prev", "older", "newest" };

    for (uint32_t i = 0U; i < (uint32_t)EXT_OTA_SLOT_COUNT && i < 3U; i++) {
        uint8_t s = order[i];
        uint32_t total = meta->ext_slot_image_len[s];
        if (total == 0U || total > EXT_OTA_SLOT_SIZE) {
            boot_log_v("[goal4] rollback skip %s slot%u: meta len=%lu\r\n", name[i], (unsigned)s,
                       (unsigned long)total);
            continue;
        }

        boot_log_v("[goal4] rollback try %s slot%u len=%lu\r\n", name[i], (unsigned)s, (unsigned long)total);
        boot_meta_t pend;
        memset(&pend, 0, sizeof(pend));
        pend.ext_staged_slot = s;
        pend.ext_staged_len = total;
        if (service_ext_ota_try_install_from_spi(&pend)) {
            boot_log("[goal4] rollback SUCCESS from slot%u\r\n", (unsigned)s);
            return true;
        }
        boot_log("[goal4] rollback FAIL from slot%u\r\n", (unsigned)s);
    }

    return false;
}

/* 冷启动决策：外部 pending 安装、UART 更新标志、跳转 APP、Goal4 回滚、last_good 自动恢复。 */
void service_handle_reset_boot_decision(void)
{
    boot_meta_t meta;
    (void)boot_meta_load(&meta);

    /* Power-loss safe install: PENDING/INSTALLING always tries to install; never jump APP in INSTALLING. */
    if ((meta.upgrade_state == BOOT_EXT_UPGRADE_PENDING || meta.upgrade_state == BOOT_EXT_UPGRADE_INSTALLING)
        && meta.ext_staged_len > 0U && meta.ext_staged_len <= EXT_OTA_SLOT_SIZE) {
        boot_log("[ext_ota] %s install: SPI slot %u, %lu B -> internal A\r\n",
                 (meta.upgrade_state == BOOT_EXT_UPGRADE_PENDING) ? "pending" : "resuming",
                 (unsigned)meta.ext_staged_slot, (unsigned long)meta.ext_staged_len);

        /* Mark INSTALLING before touching internal flash so a reset won't jump into half-written app. */
        if (meta.upgrade_state != BOOT_EXT_UPGRADE_INSTALLING) {
            meta.upgrade_state = BOOT_EXT_UPGRADE_INSTALLING;
            if (!boot_meta_commit(&meta)) {
                boot_log("[ext_ota] meta: INSTALLING state commit FAIL\r\n");
            }
        }

        if (service_ext_ota_try_install_from_spi(&meta)) {
            boot_log("[ext_ota] cold reset after install\r\n");
            HAL_NVIC_SystemReset();
            while (1) {
            }
        }
        boot_log("[ext_ota] install FAILED; clearing SPI pending in meta\r\n");
        (void)boot_meta_load(&meta);
        meta.upgrade_state = BOOT_EXT_UPGRADE_IDLE;
        meta.ext_staged_len = 0U;
        meta.ext_staged_slot = 0U;
        if (!boot_meta_commit(&meta)) {
            boot_log("[ext_ota] meta: clear pending after install FAIL commit\r\n");
        }
    }

    (void)boot_meta_load(&meta);

    boot_log_v("update flag (meta @+0xFC): 0x%lX\r\n", (unsigned long)meta.update_flag);

    if (meta.update_flag == BOOT_UPDATE_FLAG) {
        boot_log("[boot] update_flag set -> UART OTA; clearing\r\n");
        meta.update_flag = 0xFFFFFFFFU;
        if (!boot_meta_commit(&meta)) {
            boot_log("[ext_ota] meta: update_flag clear commit FAIL\r\n");
        }
        boot_log_v("update flag after clear: 0x%lX\r\n",
                   (unsigned long)(*(__IO uint32_t *)BOOT_UPDATE_FLAG_ADDR));
    } else {
        boot_log_v("no update flag\r\n");
        uint32_t jump_base = 0U;
        service_pick_boot_base(&meta, &jump_base);
        if (jump_base != 0U) {
            if (meta.upgrade_state == BOOT_EXT_UPGRADE_INSTALLING) {
                boot_log("[ext_ota] INSTALLING: refuse jump; waiting for UART OTA / reset\r\n");
                boot_state_set(BOOT_STATE_CHECK_UPDATE_PATH);
                return;
            }
#if BOOT_GOAL4_ENABLE
            if (meta.boot_attempts >= (uint8_t)BOOT_MAX_BOOT_ATTEMPTS) {
                boot_log("[goal4] max boot attempts (%u): try rollback from SPI history\r\n",
                         (unsigned)BOOT_MAX_BOOT_ATTEMPTS);

                if (service_goal4_try_rollback_from_spi_history(&meta)) {
                    boot_log("[goal4] rollback done; cold reset\r\n");
                    HAL_NVIC_SystemReset();
                    while (1) {
                    }
                }

                boot_log("[goal4] rollback unavailable/failed: staying for UART OTA\r\n");
                meta.boot_attempts = 0U;
                meta.health_ok = 0U;
                if (!boot_meta_commit(&meta)) {
                    boot_log("[goal4] meta: commit after rollback exhaustion FAIL\r\n");
                }
                boot_state_set(BOOT_STATE_GOAL4_BLOCKED);
            } else {
                uint8_t prev = meta.boot_attempts;
                meta.health_ok = 0U;
                if (meta.boot_attempts < 255U) {
                    meta.boot_attempts++;
                }
                boot_log_v("[goal4] record boot attempt: %u -> %u (max %u), health_ok cleared -> "
                           "meta commit\r\n",
                           (unsigned)prev, (unsigned)meta.boot_attempts,
                           (unsigned)BOOT_MAX_BOOT_ATTEMPTS);
                if (!boot_meta_commit(&meta)) {
                    boot_log("[goal4] meta: boot_attempts commit FAIL\r\n");
                }
                boot_log("[boot] jump app 0x%08lX\r\n", (unsigned long)jump_base);
                cpu_boot_jump_to_app(jump_base);
                while (1) {
                    boot_log("jump returned (unexpected)\r\n");
                }
            }
#else
            boot_log("[boot] jump app 0x%08lX\r\n", (unsigned long)jump_base);
            cpu_boot_jump_to_app(jump_base);
            while (1) {
                boot_log("jump returned (unexpected)\r\n");
            }
#endif
        } else {
            /* Condition A: internal app invalid -> try restore from last_good (external persist). */
            ext_persist_rec_t pr;
            if (ext_persist_load(&pr) && pr.last_good_slot < (uint8_t)EXT_OTA_SLOT_COUNT
                && meta.ext_slot_image_len[pr.last_good_slot] != 0U) {
                boot_log("[ext_ota] auto-restore: internal invalid -> try last_good slot%u len=%lu\r\n",
                         (unsigned)pr.last_good_slot, (unsigned long)meta.ext_slot_image_len[pr.last_good_slot]);
                boot_meta_t pend;
                memset(&pend, 0, sizeof(pend));
                pend.ext_staged_slot = pr.last_good_slot;
                pend.ext_staged_len = meta.ext_slot_image_len[pr.last_good_slot];
                if (service_ext_ota_try_install_from_spi(&pend)) {
                    boot_log("[ext_ota] auto-restore: SUCCESS -> cold reset\r\n");
                    HAL_NVIC_SystemReset();
                    while (1) {
                    }
                }
                boot_log("[ext_ota] auto-restore: FAIL\r\n");
            }
            boot_log("no valid app (pending/active), waiting for .bin over UART\r\n");
        }
    }
}

/* 片内编程成功后提交 meta：固定 active=A、清 pending/目标槽；Goal4 时清零 boot_attempts 等。 */
static bool service_ota_commit_after_install(void)
{
    boot_meta_t meta;
    (void)boot_meta_load(&meta);
    meta.active_slot = BOOT_META_SLOT_A;
    meta.pending_slot = BOOT_META_SLOT_NONE;
    meta.ota_target_slot = BOOT_OTA_TARGET_USE_INACTIVE;
#if BOOT_GOAL4_ENABLE
    boot_log("[goal4] OTA done: active_slot=A, attempts %u -> 0, health_ok -> 0, meta commit\r\n",
             (unsigned)meta.boot_attempts);
    meta.boot_attempts = 0U;
    meta.health_ok = 0U;
#else
    boot_log("[boot] OTA done: active_slot=A, meta commit\r\n");
#endif
    return boot_meta_commit(&meta);
}

/* 传统整包 UART OTA（已禁用）：提示使用 paged 流程。 */
download_result_t service_receive_ota_image(uint8_t *work_buf, uint32_t *size_out)
{
    (void)work_buf;
    (void)size_out;
    boot_log("[ota] legacy UART whole-image disabled; use paged OTA (--paged)\r\n");
    return DOWNLOAD_ERR_SIZE_INVALID;
}

/* 仅收 paged 头并整段写入外部 SPI（单步 API，供需要分步调用的场景）。 */
download_result_t service_receive_ota_paged_step1(uint8_t *work_buf)
{
    uint8_t slot = 0U;
    download_result_t dr = download_paged_receive_and_program(work_buf, &slot);
    if (dr != DOWNLOAD_OK) {
        return dr;
    }
    boot_log_v("[ext_ota] staged on SPI NOR slot %u; install on next boot (internal not programmed yet)\r\n",
               (unsigned)slot);
    return DOWNLOAD_OK;
}

/* 先收 4 字节探测：paged 魔数则走外部 SPI staging；否则拒绝并提示使用 --paged。 */
download_result_t service_receive_ota_auto(uint8_t *work_buf)
{
    if (work_buf == NULL) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    /* One line must include both "[paged] wait header" and "wait for image size" for host probes; finish TX before Receive. */
    boot_log("[paged] wait header - wait for image size (4-byte probe: paged magic or LE total len)...\r\n");

    uint8_t pe[4];
    if (HAL_UART_Receive(&huart3, pe, 4U, (uint32_t)BOOT_DL_SIZE_TIMEOUT_MS) != HAL_OK) {
        boot_log("[ota] 4-byte probe timeout\r\n");
        return DOWNLOAD_ERR_SIZE_TIMEOUT;
    }

    uint32_t w = (uint32_t)pe[0] | ((uint32_t)pe[1] << 8U) | ((uint32_t)pe[2] << 16U) | ((uint32_t)pe[3] << 24U); // 探测字：魔数或 LE 总长

    if (w == OTA_PAGED_HDR_MAGIC) {
        /* Do not boot_log here: host sends 16 B in one burst; blocking TX before the remaining 12 B
         * HAL_UART_Receive can overrun RX and NACK. Routing is logged from paged_download as hdr ok. */
        uint8_t slot = 0U;
        download_result_t dr = download_paged_receive_after_magic_prefix(pe, work_buf, &slot);
        if (dr != DOWNLOAD_OK) {
            return dr;
        }
        boot_log_v("[ext_ota] staged on SPI NOR slot %u; install on next boot (internal not programmed yet)\r\n",
                   (unsigned)slot);
        return DOWNLOAD_OK;
    }

    boot_log("[ota] probe is not paged magic - legacy UART disabled (use --paged)\r\n");
    return DOWNLOAD_ERR_SIZE_INVALID;
}

/* 解析 RAM 中 .ota（或裸 bin，但本工程拒绝裸 bin），擦写片内槽 A 并提交 meta。 */
bool service_erase_and_program_app(const uint8_t *buf, uint32_t image_size)
{
    bool wrapped;
    uint8_t hdr_slot;
    const uint8_t *payload;
    uint32_t payload_len;

    if (buf == NULL || image_size == 0U) {
        boot_log("[ota] OTA abort: empty image\r\n");
        return false;
    }

    if (!ota_image_resolve(buf, image_size, &wrapped, &hdr_slot, &payload, &payload_len)) {
        boot_log("[ota] OTA abort: parse failed (use pack_ota.py, slot A only)\r\n");
        return false;
    }

    (void)hdr_slot;
    uint32_t dst = BOOT_SLOT_A_START;
    uint32_t cap = BOOT_SLOT_A_SIZE;

    if (!wrapped) {
        boot_log("[ota] raw bin not supported; use .ota with 32 B header\r\n");
        return false;
    }

    if (payload_len > cap) {
        boot_log("[ota] OTA abort: payload %lu B > cap %lu B\r\n", (unsigned long)payload_len,
                 (unsigned long)cap);
        return false;
    }

    boot_log("[ota] program slot A dst=0x%08lX payload %lu B\r\n", (unsigned long)dst,
             (unsigned long)payload_len);

    boot_log("erasing app region...\r\n");
    BoardLed_SetMode(BOARD_LED_MODE_OTA_FLASHING);
    if (fpt_erase_range(dst, payload_len) != FPT_OK) {
        boot_log("[ota] erase range FAIL\r\n");
        return false;
    }

    boot_log("programming flash...\r\n");
    if (fpt_program_region(payload, dst, payload_len) != FPT_OK) {
        boot_log("[ota] program region FAIL\r\n");
        return false;
    }
    boot_log("flash program done\r\n");

    if (!service_ota_commit_after_install()) {
        boot_log("[ota] meta commit after install FAIL\r\n");
        return false;
    }

    return true;
}

/* OTA 完成后 NVIC 冷复位。 */
void service_system_reset_after_ota(void)
{
    boot_log_v("[boot] NVIC_SystemReset -> cold boot\r\n");
    // BoardLed_SetMode(BOARD_LED_MODE_OTA_SUCCESS);
    // {
    //     uint32_t t0 = HAL_GetTick();
    //     while ((HAL_GetTick() - t0) < 700U) {
    //         BoardLed_Poll();
    //     }
    // }
    HAL_NVIC_SystemReset();
    while (1) {
    }
}

/* 调试/备用：直接跳转到固定 APP 入口（与正常冷启动决策路径不同）。 */
void service_jump_to_application(void)
{
    boot_log("jumping to application...\r\n");
    boot_log("VTOR before jump: 0x%lX\r\n", (unsigned long)SCB->VTOR);
    cpu_boot_jump_to_app(BOOT_APP_START_ADDRESS);
}

/* 将 download_result_t 映射为简短英文说明串（日志/人机）。 */
const char *service_download_err_cstr(download_result_t dr)
{
    switch (dr) {
    case DOWNLOAD_ERR_SIZE_TIMEOUT:
        return "size recv timeout";
    case DOWNLOAD_ERR_IMAGE_TIMEOUT:
        return "image recv timeout";
    case DOWNLOAD_ERR_SIZE_INVALID:
        return "invalid image size";
    case DOWNLOAD_ERR_INVALID_ARG:
        return "download invalid arg";
    case DOWNLOAD_ERR_PAGED_HEADER:
        return "paged header bad/timeout";
    case DOWNLOAD_ERR_PAGED_PAGE:
        return "paged page timeout";
    case DOWNLOAD_ERR_PAGED_END:
        return "paged END bad/timeout";
    case DOWNLOAD_ERR_OTA_FLASH_FAILED:
        return "OTA flash/meta failed";
    default:
        return "download failed";
    }
}
