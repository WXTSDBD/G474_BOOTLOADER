#include "paged_download.h"
#include "boot_config.h"
#include "boot_layout.h"
#include "boot_log.h"
#include "fpt.h"

#include "stm32g4xx_hal.h"
#include "usart.h"

#include <stdbool.h>
#include <string.h>

static void paged_tx_u8(uint8_t b)
{
    (void)HAL_UART_Transmit(&huart3, &b, 1U, 1000U);
}

static uint32_t paged_slot_base(uint8_t slot_id)
{
    return (slot_id == 0U) ? BOOT_SLOT_A_START : BOOT_SLOT_B_START;
}

static bool paged_hdr_valid(const ota_paged_hdr_t *h)
{
    if (h->magic != OTA_PAGED_HDR_MAGIC) {
        return false;
    }
    if (h->version != OTA_PAGED_HDR_VERSION) {
        return false;
    }
    if (h->slot > 1U) {
        return false;
    }
    if (h->bin_len == 0U) {
        return false;
    }
    uint32_t cap = (h->slot == 0U) ? BOOT_SLOT_A_SIZE : BOOT_SLOT_B_SIZE;
    if (h->bin_len > cap) {
        return false;
    }
    return true;
}

/** After full valid header: erase, first ACK, pages, END. */
static download_result_t paged_run_programming_session(const ota_paged_hdr_t *hdr, uint8_t *page_buf,
                                                       uint8_t *slot_out)
{
    /* Do not ACK yet: host must not send data pages until erase completes. */

    uint32_t dst = paged_slot_base(hdr->slot);
    uint32_t n_pages = (hdr->bin_len + (uint32_t)BOOT_OTA_PAGE_SIZE - 1U) / (uint32_t)BOOT_OTA_PAGE_SIZE;
    boot_log("[paged] hdr ok slot=%u dst=0x%08lX bin_len=%lu pages=%lu -> erase\r\n", (unsigned)hdr->slot,
             (unsigned long)dst, (unsigned long)hdr->bin_len, (unsigned long)n_pages);

    boot_log("[paged] erasing %lu B...\r\n", (unsigned long)hdr->bin_len);
    fpt_erase_range(dst, hdr->bin_len);
    boot_log("[paged] programming...\r\n");

    paged_tx_u8(OTA_PAGED_ACK);

    for (uint32_t i = 0U; i < n_pages; i++) {
        if (HAL_UART_Receive(&huart3, page_buf, (uint16_t)BOOT_OTA_PAGE_SIZE, (uint32_t)BOOT_PAGED_CHUNK_TIMEOUT_MS)
            != HAL_OK) {
            boot_log("[paged] page %lu recv timeout/fail\r\n", (unsigned long)(i + 1U));
            paged_tx_u8(OTA_PAGED_NACK);
            return DOWNLOAD_ERR_PAGED_PAGE;
        }

        uint32_t offset = i * (uint32_t)BOOT_OTA_PAGE_SIZE;
        uint32_t chunk = hdr->bin_len - offset;
        if (chunk > (uint32_t)BOOT_OTA_PAGE_SIZE) {
            chunk = (uint32_t)BOOT_OTA_PAGE_SIZE;
        }
        fpt_program_region(page_buf, dst + offset, chunk);

        paged_tx_u8(OTA_PAGED_ACK);
        boot_log("[paged] page %lu/%lu programmed\r\n", (unsigned long)(i + 1U), (unsigned long)n_pages);
    }

    boot_log("flash program done\r\n");

    uint8_t endb = 0U;
    if (HAL_UART_Receive(&huart3, &endb, 1U, (uint32_t)BOOT_PAGED_CHUNK_TIMEOUT_MS) != HAL_OK) {
        boot_log("[paged] END byte timeout\r\n");
        paged_tx_u8(OTA_PAGED_NACK);
        return DOWNLOAD_ERR_PAGED_END;
    }
    if (endb != OTA_PAGED_CMD_END) {
        boot_log("[paged] bad END 0x%02X\r\n", (unsigned)endb);
        paged_tx_u8(OTA_PAGED_NACK);
        return DOWNLOAD_ERR_PAGED_END;
    }

    paged_tx_u8(OTA_PAGED_ACK);
    *slot_out = hdr->slot;
    boot_log("[paged] END ok, session complete\r\n");
    return DOWNLOAD_OK;
}

download_result_t download_paged_receive_after_magic_prefix(const uint8_t magic_le4[4], uint8_t *page_buf,
                                                            uint8_t *slot_out)
{
    if (magic_le4 == NULL || page_buf == NULL || slot_out == NULL) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    ota_paged_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(&hdr.magic, magic_le4, 4U);

    /* Host should send magic (4 B) then the rest after a short delay so this Receive(12) is active
     * before bytes arrive; one 16-byte burst can overrun RX on F1 (single DR) if this call starts late. */
    if (HAL_UART_Receive(&huart3, (uint8_t *)&hdr + 4U, (uint16_t)(sizeof(hdr) - 4U),
                         (uint32_t)BOOT_PAGED_CHUNK_TIMEOUT_MS)
        != HAL_OK) {
        boot_log("[paged] header tail (12 B) timeout\r\n");
        paged_tx_u8(OTA_PAGED_NACK);
        return DOWNLOAD_ERR_PAGED_HEADER;
    }

    if (!paged_hdr_valid(&hdr)) {
        boot_log("[paged] bad header (magic/ver/slot/len)\r\n");
        paged_tx_u8(OTA_PAGED_NACK);
        return DOWNLOAD_ERR_PAGED_HEADER;
    }

    return paged_run_programming_session(&hdr, page_buf, slot_out);
}

download_result_t download_paged_receive_and_program(uint8_t *page_buf, uint8_t *slot_out)
{
    if (page_buf == NULL || slot_out == NULL) {
        return DOWNLOAD_ERR_INVALID_ARG;
    }

    ota_paged_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));

    boot_log("[paged] wait header (%u B)...\r\n", (unsigned)sizeof(hdr));

    if (HAL_UART_Receive(&huart3, (uint8_t *)&hdr, (uint16_t)sizeof(hdr), (uint32_t)BOOT_PAGED_CHUNK_TIMEOUT_MS)
        != HAL_OK) {
        boot_log("[paged] header timeout\r\n");
        paged_tx_u8(OTA_PAGED_NACK);
        return DOWNLOAD_ERR_PAGED_HEADER;
    }

    if (!paged_hdr_valid(&hdr)) {
        boot_log("[paged] bad header (magic/ver/slot/len)\r\n");
        paged_tx_u8(OTA_PAGED_NACK);
        return DOWNLOAD_ERR_PAGED_HEADER;
    }

    return paged_run_programming_session(&hdr, page_buf, slot_out);
}
