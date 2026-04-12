/*
 * boot_layout.h — STM32G4 片内 Flash 映射（须与 MDK scatter / 应用链接一致）。
 * Bootloader 64KB @0x08000000；应用 64KB @0x08010000；元数据 256B @0x0800FC00。
 */
#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>

#define BOOT_FLASH_BASE            (0x08000000U)
#define BOOT_FLASH_TOTAL_SIZE      (0x00080000U)

#define BOOT_FLASH_PAGE_SIZE       (0x800U)

#define BOOT_BOOTLOADER_START      (BOOT_FLASH_BASE)
#define BOOT_BOOTLOADER_SIZE       (0x00010000U)

#define BOOT_RECOVERY_START        (BOOT_BOOTLOADER_START)
#define BOOT_RECOVERY_SIZE         (BOOT_BOOTLOADER_SIZE)

#define BOOT_METADATA_PAGE_START   (0x0800FC00U)

#define BOOT_SLOT_A_START          (0x08010000U)
#define BOOT_SLOT_A_SIZE           (0x00010000U)

#define BOOT_APP_START_ADDRESS     (BOOT_SLOT_A_START)

#define BOOT_APP_SLOT_SIZE_MAX     (BOOT_SLOT_A_SIZE)

#endif /* BOOT_LAYOUT_H */
