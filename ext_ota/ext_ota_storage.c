#include "ext_ota_storage.h"
#include "ext_ota_layout.h"
#include "boot_log.h"

#include <string.h>

#define W25_SECTOR_SIZE  (4096U)
#define WRITE_CHUNK      (256U)

static bool addr_range_ok(uint8_t slot_idx, uint32_t offset, uint32_t len)
{
    if (!ExtOtaStorage_SlotValid(slot_idx)) {
        return false;
    }
    if (offset > EXT_OTA_SLOT_SIZE || len > EXT_OTA_SLOT_SIZE - offset) {
        return false;
    }
    return true;
}

bool ExtOtaStorage_SlotValid(uint8_t slot_idx)
{
    return (slot_idx < EXT_OTA_SLOT_COUNT);
}

bool ExtOtaStorage_EraseSlot(W25QXX_Handle *hf, uint8_t slot_idx)
{
    if (hf == NULL || !ExtOtaStorage_SlotValid(slot_idx)) {
        return false;
    }
    uint32_t base = ext_ota_slot_base(slot_idx);
    if (base == 0xFFFFFFFFU) {
        return false;
    }
    uint32_t n_sectors = EXT_OTA_SLOT_SIZE / W25_SECTOR_SIZE;
    uint32_t sec_first = base / W25_SECTOR_SIZE;
    for (uint32_t i = 0U; i < n_sectors; i++) {
        W25QXX_Erase_Sector(hf, sec_first + i);
    }
    return true;
}

bool ExtOtaStorage_Write(W25QXX_Handle *hf, uint8_t slot_idx, uint32_t offset, const uint8_t *data,
                         uint32_t len)
{
    if (hf == NULL || data == NULL || len == 0U) {
        return false;
    }
    if (!addr_range_ok(slot_idx, offset, len)) {
        return false;
    }
    uint32_t base = ext_ota_slot_base(slot_idx);
    uint32_t addr = base + offset;

    uint32_t left = len;
    uint32_t pos = 0U;
    uint8_t chunk[WRITE_CHUNK];

    while (left > 0U) {
        uint16_t n = (left > WRITE_CHUNK) ? (uint16_t)WRITE_CHUNK : (uint16_t)left;
        memcpy(chunk, data + pos, n);
        W25QXX_Write(hf, chunk, addr + pos, n);
        pos += n;
        left -= n;
    }
    return true;
}

bool ExtOtaStorage_Read(W25QXX_Handle *hf, uint8_t slot_idx, uint32_t offset, uint8_t *data, uint32_t len)
{
    if (hf == NULL || data == NULL || len == 0U) {
        return false;
    }
    if (!addr_range_ok(slot_idx, offset, len)) {
        return false;
    }
    uint32_t base = ext_ota_slot_base(slot_idx);
    uint32_t addr = base + offset;

    uint32_t left = len;
    uint32_t pos = 0U;
    while (left > 0U) {
        uint16_t n = (left > 65535U) ? 65535U : (uint16_t)left;
        W25QXX_Read(hf, data + pos, addr + pos, n);
        pos += n;
        left -= n;
    }
    return true;
}

bool ExtOtaStorage_EraseAbsSector(W25QXX_Handle *hf, uint32_t abs_addr)
{
    if (hf == NULL) {
        return false;
    }
    uint32_t sec = abs_addr / W25_SECTOR_SIZE;
    W25QXX_Erase_Sector(hf, sec);
    return true;
}

bool ExtOtaStorage_WriteAbs(W25QXX_Handle *hf, uint32_t abs_addr, const uint8_t *data, uint32_t len)
{
    if (hf == NULL || data == NULL || len == 0U) {
        return false;
    }
    uint32_t left = len;
    uint32_t pos = 0U;
    uint8_t chunk[WRITE_CHUNK];
    while (left > 0U) {
        uint16_t n = (left > WRITE_CHUNK) ? (uint16_t)WRITE_CHUNK : (uint16_t)left;
        memcpy(chunk, data + pos, n);
        W25QXX_Write(hf, chunk, abs_addr + pos, n);
        pos += n;
        left -= n;
    }
    return true;
}

bool ExtOtaStorage_ReadAbs(W25QXX_Handle *hf, uint32_t abs_addr, uint8_t *data, uint32_t len)
{
    if (hf == NULL || data == NULL || len == 0U) {
        return false;
    }
    uint32_t left = len;
    uint32_t pos = 0U;
    while (left > 0U) {
        uint16_t n = (left > 65535U) ? 65535U : (uint16_t)left;
        W25QXX_Read(hf, data + pos, abs_addr + pos, n);
        pos += n;
        left -= n;
    }
    return true;
}

#define SELFTEST_PROBE_LEN  (32U)
#define DIAG_N              (8U)
#define SWEEP_PROGRESS_SEC  (32U)

static uint8_t s_ext_ota_self_w[SELFTEST_PROBE_LEN];
static uint8_t s_ext_ota_self_r[SELFTEST_PROBE_LEN];

static void selftest_log_hex8(const char *tag, const uint8_t *p)
{
    boot_log("%s %02X%02X%02X%02X %02X%02X%02X%02X\r\n", tag, p[0], p[1], p[2], p[3], p[4], p[5], p[6],
             p[7]);
}

bool ExtOtaStorage_SelfTest(W25QXX_Handle *hf)
{
    if (hf == NULL) {
        boot_log("[ext_ota] selftest: null handle\r\n");
        return false;
    }

    const uint8_t slot = 0U;
    uint32_t base = ext_ota_slot_base(slot);
    if (base == 0xFFFFFFFFU) {
        return false;
    }

    uint32_t n_sectors = EXT_OTA_SLOT_SIZE / W25_SECTOR_SIZE;
    uint8_t sample[DIAG_N];
    uint8_t raw_head[DIAG_N];

    boot_log("[ext_ota] sweep slot%u: sec 0..%lu (~%lu s erase)\r\n", (unsigned)slot,
             (unsigned long)(n_sectors - 1U), (unsigned long)n_sectors);
    boot_log("[ext_ota] diag: SR=0x%02X id=0x%04X\r\n", (unsigned)W25QXX_ReadSR(hf), (unsigned)hf->flash_id);

    for (uint32_t si = 0U; si < n_sectors; si++) {
        uint32_t off = si * W25_SECTOR_SIZE;
        uint32_t abs_addr = base + off;
        uint32_t abs_sec = abs_addr / W25_SECTOR_SIZE;

        if ((si % SWEEP_PROGRESS_SEC) == 0U) {
            boot_log("[ext_ota] sweep ... sec=%lu abs=0x%08lX\r\n", (unsigned long)si, (unsigned long)abs_addr);
        }

        W25QXX_Erase_Sector(hf, abs_sec);

        W25QXX_Read(hf, sample, abs_addr, (uint16_t)DIAG_N);
        for (uint32_t j = 0U; j < DIAG_N; j++) {
            if (sample[j] != 0xFFU) {
                boot_log("[ext_ota] FAIL post_erase sec=%lu abs=0x%08lX SR=0x%02X\r\n", (unsigned long)si,
                         (unsigned long)abs_addr, (unsigned)W25QXX_ReadSR(hf));
                selftest_log_hex8("[ext_ota] got:", sample);
                return false;
            }
        }

        for (uint32_t j = 0U; j < SELFTEST_PROBE_LEN; j++) {
            s_ext_ota_self_w[j] = (uint8_t)(0xA5U ^ (j & 0xFFU) ^ (uint8_t)(si & 0xFFU));
        }

        if (!ExtOtaStorage_Write(hf, slot, off, s_ext_ota_self_w, SELFTEST_PROBE_LEN)) {
            boot_log("[ext_ota] FAIL write sec=%lu abs=0x%08lX\r\n", (unsigned long)si, (unsigned long)abs_addr);
            return false;
        }

        W25QXX_Read(hf, raw_head, abs_addr, (uint16_t)DIAG_N);

        memset(s_ext_ota_self_r, 0, sizeof(s_ext_ota_self_r));
        if (!ExtOtaStorage_Read(hf, slot, off, s_ext_ota_self_r, SELFTEST_PROBE_LEN)) {
            boot_log("[ext_ota] FAIL read sec=%lu abs=0x%08lX\r\n", (unsigned long)si, (unsigned long)abs_addr);
            return false;
        }

        if (memcmp(s_ext_ota_self_w, s_ext_ota_self_r, SELFTEST_PROBE_LEN) != 0) {
            boot_log("[ext_ota] FAIL cmp sec=%lu abs=0x%08lX SR=0x%02X\r\n", (unsigned long)si,
                     (unsigned long)abs_addr, (unsigned)W25QXX_ReadSR(hf));
            selftest_log_hex8("[ext_ota] expect:", s_ext_ota_self_w);
            selftest_log_hex8("[ext_ota] ext_rd:", s_ext_ota_self_r);
            selftest_log_hex8("[ext_ota] raw_rd:", raw_head);
            if (memcmp(s_ext_ota_self_w, raw_head, DIAG_N) == 0 &&
                memcmp(s_ext_ota_self_w, s_ext_ota_self_r, DIAG_N) != 0) {
                boot_log("[ext_ota] diag: raw OK ext FAIL -> ExtOtaStorage_Read\r\n");
            } else if (memcmp(s_ext_ota_self_w, raw_head, DIAG_N) != 0) {
                boot_log("[ext_ota] diag: raw mismatch -> write/WP/capacity\r\n");
            }
            return false;
        }
    }

    boot_log("[ext_ota] sweep: OK all %lu sectors (probe %u B/sector)\r\n", (unsigned long)n_sectors,
             (unsigned)SELFTEST_PROBE_LEN);
    return true;
}
