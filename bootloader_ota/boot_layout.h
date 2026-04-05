/**
 * @file boot_layout.h
 * @brief STM32F103 64KB Flash map — phase 0 single source of truth (see FLASH_LAYOUT.md).
 *
 * Must match MDK scatter (bootloader size) and app linker (BOOT_APP_START_ADDRESS).
 */
#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>

#define BOOT_FLASH_BASE            (0x08000000U)
#define BOOT_FLASH_TOTAL_SIZE      (0x00010000U) /* 64KB */

/** STM32F103 medium-density flash page size */
#define BOOT_FLASH_PAGE_SIZE       (0x800U)

/** Bootloader only — must match F1_OTA.sct LR_IROM1 */
#define BOOT_BOOTLOADER_START      (BOOT_FLASH_BASE)
#define BOOT_BOOTLOADER_SIZE       (0x00005000U) /* 20KB */

/**
 * Logical Recovery: on 64KB this project shares the same physical region as Boot.
 * Kept for roadmap / larger chips.
 */
#define BOOT_RECOVERY_START        (BOOT_BOOTLOADER_START)
#define BOOT_RECOVERY_SIZE         (BOOT_BOOTLOADER_SIZE)

/**
 * Metadata page: update flag, future counters / A-B metadata (do not OTA-program this page).
 */
#define BOOT_METADATA_PAGE_START   (0x0800FC00U)

/** Slot A — APP1 link base (20 KB, 20 × 1 KB pages) */
#define BOOT_SLOT_A_START          (BOOT_BOOTLOADER_START + BOOT_BOOTLOADER_SIZE)
#define BOOT_SLOT_A_SIZE           (20U * BOOT_FLASH_PAGE_SIZE) /* 0x5000 */

/** Slot B — APP2 link base (20 KB); fixed size so A/B stay symmetric (gap 0x0800F000..0x0800FBFF unused). */
#define BOOT_SLOT_B_START          (BOOT_SLOT_A_START + BOOT_SLOT_A_SIZE) /* 0x0800A000 */
#define BOOT_SLOT_B_SIZE           (20U * BOOT_FLASH_PAGE_SIZE) /* 0x5000 */

/** Active application base (phase 0: Slot A) */
#define BOOT_APP_START_ADDRESS     (BOOT_SLOT_A_START)

/** Max length for one OTA image spanning Slot A+B up to metadata (single-image protocol today) */
#define BOOT_APP_SLOT_SIZE_MAX     (BOOT_METADATA_PAGE_START - BOOT_APP_START_ADDRESS)

#endif /* BOOT_LAYOUT_H */
