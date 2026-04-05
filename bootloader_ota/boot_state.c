#include "boot_state.h"
#include "boot_config.h"
#include "boot_log.h"
#include "boot_service.h"
#include "boot_telemetry.h"


#include "stm32g4xx_hal.h"

static volatile boot_state_t s_boot_state = BOOT_STATE_INIT;

void boot_state_set(boot_state_t s)
{
    s_boot_state = s;
}

boot_state_t boot_state_get(void)
{
    return s_boot_state;
}

const char *boot_state_str(boot_state_t s)
{
    switch (s) {
    case BOOT_STATE_INIT:
        return "INIT";
    case BOOT_STATE_CHECK_UPDATE_PATH:
        return "CHECK";
    case BOOT_STATE_UART_OTA_RECV:
        return "UART_RECV";
    case BOOT_STATE_FLASH_PROGRAM:
        return "FLASH";
    case BOOT_STATE_JUMP_APPLICATION:
        return "JUMP";
    case BOOT_STATE_GOAL4_BLOCKED:
        return "GOAL4";
    case BOOT_STATE_ERROR:
        return "ERR";
    default:
        return "?";
    }
}

static void boot_state_fatal_blink_forever(void)
{
//    BoardLed_SetMode(BOARD_LED_MODE_FATAL);
//    for (;;) {
//        BoardLed_Poll();
//    }
}

void boot_state_run(uint8_t *work_buf)
{
    boot_state_set(BOOT_STATE_INIT);
    service_log_boot_banner();
    boot_telemetry_log_line();

    boot_state_set(BOOT_STATE_CHECK_UPDATE_PATH);
    service_handle_reset_boot_decision();
    boot_telemetry_log_line();

    while (1) {
//        BoardLed_Poll();
        boot_state_set(BOOT_STATE_UART_OTA_RECV);
//        BoardLed_SetMode(BOARD_LED_MODE_OTA_RECEIVING);
        download_result_t dl = service_receive_ota_auto(work_buf);
        if (dl != DOWNLOAD_OK) {
            boot_state_set(BOOT_STATE_ERROR);
//            BoardLed_SetMode(BOARD_LED_MODE_ERROR);
            boot_log("%s\r\n", service_download_err_cstr(dl));
            boot_telemetry_log_line();
            boot_log("[ota] retry: waiting for 4-byte probe again\r\n");
            // {
            //     uint32_t e0 = HAL_GetTick();
            //     while ((HAL_GetTick() - e0) < 500U) {
            //         BoardLed_Poll();
            //     }
            // }
            // BoardLed_SetMode(BOARD_LED_MODE_BOOTLOADER_WAIT);
            continue;
        }

        boot_state_set(BOOT_STATE_FLASH_PROGRAM);
        boot_telemetry_log_line();
        boot_state_set(BOOT_STATE_JUMP_APPLICATION);
        boot_telemetry_log_line();
        service_system_reset_after_ota();

        boot_state_set(BOOT_STATE_ERROR);
        boot_log("[ota] reset after OTA did not occur (unexpected)\r\n");
        boot_telemetry_log_line();
//        boot_state_fatal_blink_forever();
    }
}
