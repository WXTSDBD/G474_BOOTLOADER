/**
 * @file boot_layout.h
 * @brief STM32G4 Flash map — must match MDK scatter (G4_OTA_BOOTLOADER / G4_OTA_APP .sct).
 *
 * Bootloader: 64 KB @ 0x08000000
 * Slot A:     64 KB @ 0x08010000 (APP default link base)
 * Slot B:     64 KB @ 0x08020000
 * Metadata:   256 B @ 0x0800FC00 (last KB of bootloader region; do not OTA-program)
 */
#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>

#define BOOT_FLASH_BASE            (0x08000000U)
/** Whole on-chip Flash (adjust if your G4 part is not 512 KB). */
#define BOOT_FLASH_TOTAL_SIZE      (0x00080000U)

/** STM32G4: 2 KB page (see RM0440). */
#define BOOT_FLASH_PAGE_SIZE       (0x800U)

#define BOOT_BOOTLOADER_START      (BOOT_FLASH_BASE)
#define BOOT_BOOTLOADER_SIZE       (0x00010000U) /* 64 KB — match LR_IROM1 in G4_OTA_BOOTLOADER.sct */

#define BOOT_RECOVERY_START        (BOOT_BOOTLOADER_START)
#define BOOT_RECOVERY_SIZE         (BOOT_BOOTLOADER_SIZE)

#define BOOT_METADATA_PAGE_START   (0x0800FC00U)

#define BOOT_SLOT_A_START          (0x08010000U)
#define BOOT_SLOT_A_SIZE           (0x00010000U) /* 64 KB — match app ER_IROM1 start/size (slot A) */

#define BOOT_SLOT_B_START          (0x08020000U)
#define BOOT_SLOT_B_SIZE           (0x00010000U) /* 64 KB */

#define BOOT_APP_START_ADDRESS     (BOOT_SLOT_A_START)

/** Max payload per slot for legacy UART size check (one image programs one slot). */
#define BOOT_APP_SLOT_SIZE_MAX     (BOOT_SLOT_A_SIZE)

#endif /* BOOT_LAYOUT_H */
