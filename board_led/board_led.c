#include "board_led.h"

void BoardLed_On(uint16_t pin_mask)
{
    HAL_GPIO_WritePin(BOARD_LED_PORT, pin_mask, GPIO_PIN_RESET);
}

void BoardLed_Off(uint16_t pin_mask)
{
    HAL_GPIO_WritePin(BOARD_LED_PORT, pin_mask, GPIO_PIN_SET);
}

void BoardLed_Toggle(uint16_t pin_mask)
{
    HAL_GPIO_TogglePin(BOARD_LED_PORT, pin_mask);
}

void BoardLed_Blink(uint16_t pin_mask, uint8_t times, uint16_t period_ms)
{
    for (uint8_t i = 0; i < times; i++) {
        BoardLed_On(pin_mask);
        HAL_Delay(period_ms / 2);
        BoardLed_Off(pin_mask);
        HAL_Delay(period_ms / 2);
    }
}

void BoardLed_Panic_Chase_Forever(void)
{
    for (;;) {
        BoardLed_On(BOARD_LED_PIN_13);
        HAL_Delay(100);
        BoardLed_Off(BOARD_LED_PIN_13);
        BoardLed_On(BOARD_LED_PIN_14);
        HAL_Delay(100);
        BoardLed_Off(BOARD_LED_PIN_14);
        BoardLed_On(BOARD_LED_PIN_15);
        HAL_Delay(100);
        BoardLed_Off(BOARD_LED_PIN_15);
    }
}

void BoardLed_Success_All_Blink(uint8_t repeats, uint16_t on_ms, uint16_t off_ms)
{
    for (uint8_t i = 0; i < repeats; i++) {
        BoardLed_On(BOARD_LED_MASK_ALL);
        HAL_Delay(on_ms);
        BoardLed_Off(BOARD_LED_MASK_ALL);
        HAL_Delay(off_ms);
    }
}

void BoardLed_FlashInitFail_Forever(void)
{
    for (;;) {
        BoardLed_Blink(BOARD_LED_PIN_14, 1, 200);
    }
}
