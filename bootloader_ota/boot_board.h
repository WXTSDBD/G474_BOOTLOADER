/*
 * boot_board.h — 板级引脚（状态 LED 等），按硬件修改。
 */
#ifndef BOOT_BOARD_H
#define BOOT_BOARD_H

#include "stm32g4xx_hal.h"

#define BOOT_STATUS_LED_GPIO_Port GPIOC
#define BOOT_STATUS_LED_Pin       GPIO_PIN_15

#endif /* BOOT_BOARD_H */
