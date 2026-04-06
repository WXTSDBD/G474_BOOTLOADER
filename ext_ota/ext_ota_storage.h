/**
 * @file ext_ota_storage.h
 * @brief External flash OTA slot API (isolates W25Q driver; swap chip = edit .c only).
 */
#ifndef EXT_OTA_STORAGE_H
#define EXT_OTA_STORAGE_H

#include "w25qxx.h"
#include <stdbool.h>
#include <stdint.h>

bool ExtOtaStorage_SlotValid(uint8_t slot_idx);

/** Erase entire slot region (all 4 KiB sectors in range). */
bool ExtOtaStorage_EraseSlot(W25QXX_Handle *hf, uint8_t slot_idx);

bool ExtOtaStorage_Write(W25QXX_Handle *hf, uint8_t slot_idx, uint32_t offset, const uint8_t *data,
                         uint32_t len);

bool ExtOtaStorage_Read(W25QXX_Handle *hf, uint8_t slot_idx, uint32_t offset, uint8_t *data, uint32_t len);

/** Raw absolute addressing helpers (for persist area outside OTA slots). */
bool ExtOtaStorage_EraseAbsSector(W25QXX_Handle *hf, uint32_t abs_addr);
bool ExtOtaStorage_WriteAbs(W25QXX_Handle *hf, uint32_t abs_addr, const uint8_t *data, uint32_t len);
bool ExtOtaStorage_ReadAbs(W25QXX_Handle *hf, uint32_t abs_addr, uint8_t *data, uint32_t len);

/**
 * Slot 0 sector sweep: low to high, erase / verify FF / write+read per sector (slow, diagnostic).
 * Logs on USART3 via boot_log. Call after W25QXX_Init_Device().
 */
bool ExtOtaStorage_SelfTest(W25QXX_Handle *hf);

#endif /* EXT_OTA_STORAGE_H */
