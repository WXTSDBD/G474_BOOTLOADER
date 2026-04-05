/**
 * Board LED helpers (GPIOC PC13/PC14/PC15, active low).
 * Used for bring-up / self-test indication; no FSM or arbitration yet.
 */
#ifndef BOARD_LED_H
#define BOARD_LED_H

#include "stm32g4xx_hal.h"
#include <stdint.h>

#define BOARD_LED_PORT          GPIOC
#define BOARD_LED_PIN_13        GPIO_PIN_13
#define BOARD_LED_PIN_14        GPIO_PIN_14
#define BOARD_LED_PIN_15        GPIO_PIN_15
#define BOARD_LED_MASK_ALL      (GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15)

void BoardLed_On(uint16_t pin_mask);
void BoardLed_Off(uint16_t pin_mask);
void BoardLed_Toggle(uint16_t pin_mask);

/** Blink one or more LEDs (OR mask) for @p times, full period @p period_ms. */
void BoardLed_Blink(uint16_t pin_mask, uint8_t times, uint16_t period_ms);

/** Infinite: PC13 -> PC14 -> PC15 chase @ 100 ms each (error pattern). */
void BoardLed_Panic_Chase_Forever(void);

/** All LEDs on/off together, repeated (success pattern). */
void BoardLed_Success_All_Blink(uint8_t repeats, uint16_t on_ms, uint16_t off_ms);

/** W25Q init failed: PC14 single blink forever. */
void BoardLed_FlashInitFail_Forever(void);

#endif /* BOARD_LED_H */
