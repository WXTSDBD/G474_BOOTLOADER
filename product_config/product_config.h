/**
 * @file product_config.h
 * @brief Product identity, bootloader version, UART banner signature (edit only here for bumps).
 */
#ifndef PRODUCT_CONFIG_H
#define PRODUCT_CONFIG_H

/* ---- Product & version (bootloader) ---- */
#define PRODUCT_CODE "APP"

#define PRODUCT_BL_VER_MAJOR 0
#define PRODUCT_BL_VER_MINOR 0
#define PRODUCT_BL_VER_PATCH 1

/** Pre-release tag: "A", "B", "RC", or "" for release build. */
#define PRODUCT_BL_PR_TAG "RC"

/**
 * Pre-release iteration (suffix after tag). Set to 0 with PRODUCT_BL_PR_TAG "" for release:
 *   GEN V0.1.0
 * With tag "RC" and num 1:
 *   GEN V0.1.0-RC.1
 */
#define PRODUCT_BL_PR_NUM 1

#define PRODUCT_STRINGIFY_(x) #x
#define PRODUCT_STRINGIFY(x)  PRODUCT_STRINGIFY_(x)

#define PRODUCT_BL_VERSION_CORE \
    PRODUCT_CODE " V" PRODUCT_STRINGIFY(PRODUCT_BL_VER_MAJOR) "." PRODUCT_STRINGIFY(PRODUCT_BL_VER_MINOR) "." \
        PRODUCT_STRINGIFY(PRODUCT_BL_VER_PATCH)

#if (PRODUCT_BL_PR_NUM > 0)
#define PRODUCT_BL_VERSION_STRING \
    PRODUCT_BL_VERSION_CORE "-" PRODUCT_BL_PR_TAG "." PRODUCT_STRINGIFY(PRODUCT_BL_PR_NUM)
#else
#define PRODUCT_BL_VERSION_STRING PRODUCT_BL_VERSION_CORE
#endif

/** UART banner: block "BEE" (ASCII), one line per boot_log. */
#define PRODUCT_BL_BEE_LINE0 " ____    _____   _____ "
#define PRODUCT_BL_BEE_LINE1 "| __ )  | ____| | ____|"
#define PRODUCT_BL_BEE_LINE2 "|  _ \\ |  _|   |  _|  "
#define PRODUCT_BL_BEE_LINE3 "| |_) | | |___  | |___ "
#define PRODUCT_BL_BEE_LINE4 "|____/  |_____| |_____|"

#endif /* PRODUCT_CONFIG_H */
