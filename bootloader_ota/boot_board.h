/**
 * @file boot_board.h
 * @brief Board hooks for bootloader (status LED, etc.). Adjust per hardware.
 */
#ifndef BOOT_BOARD_H
#define BOOT_BOARD_H

#include "stm32g4xx_hal.h"

#define BOOT_STATUS_LED_GPIO_Port GPIOC
#define BOOT_STATUS_LED_Pin       GPIO_PIN_15

#endif /* BOOT_BOARD_H */
