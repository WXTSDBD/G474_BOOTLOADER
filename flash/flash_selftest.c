#include "flash_selftest.h"
#include "board_led.h"
#include <string.h>

#define STRESS_SECTOR   1
#define STRESS_ADDR     (STRESS_SECTOR * 4096)
#define TEST_SIZE       256
#define TEST_LOOPS      20

static uint8_t s_stress_write[TEST_SIZE];
static uint8_t s_stress_read[TEST_SIZE];

void FlashSelfTest_Run(W25QXX_Handle *hflash)
{
    HAL_GPIO_TogglePin(BOARD_LED_PORT, BOARD_LED_PIN_14);
    HAL_GPIO_TogglePin(BOARD_LED_PORT, BOARD_LED_PIN_13);
    HAL_GPIO_TogglePin(BOARD_LED_PORT, BOARD_LED_PIN_15);
    HAL_Delay(1000);
    BoardLed_On(BOARD_LED_PIN_13);

    uint8_t write_buf[] = "Hello W25Q128!";
    uint8_t read_buf[64] = {0};
    uint32_t test_addr = 0x000000;

    BoardLed_On(BOARD_LED_PIN_14);
    W25QXX_Erase_Sector(hflash, test_addr / 4096);
    BoardLed_Off(BOARD_LED_PIN_14);
    BoardLed_Blink(BOARD_LED_PIN_14, 2, 200);

    BoardLed_On(BOARD_LED_PIN_15);
    W25QXX_Write(hflash, write_buf, test_addr, sizeof(write_buf));
    BoardLed_Off(BOARD_LED_PIN_15);
    BoardLed_Blink(BOARD_LED_PIN_15, 2, 200);

    BoardLed_On(BOARD_LED_PIN_13 | BOARD_LED_PIN_14);
    W25QXX_Read(hflash, read_buf, test_addr, sizeof(write_buf));
    BoardLed_Off(BOARD_LED_PIN_13 | BOARD_LED_PIN_14);

    if (memcmp(write_buf, read_buf, sizeof(write_buf)) == 0) {
        BoardLed_Success_All_Blink(3, 200, 200);
        BoardLed_On(BOARD_LED_PIN_13);
        BoardLed_Off(BOARD_LED_PIN_14);
        BoardLed_Off(BOARD_LED_PIN_15);
    } else {
        BoardLed_Panic_Chase_Forever();
    }

    for (uint16_t i = 0; i < TEST_SIZE; i++) {
        s_stress_write[i] = (uint8_t)i;
    }

    BoardLed_Blink(BOARD_LED_PIN_15, 3, 150);
    HAL_Delay(500);

    uint32_t loop_cnt = 0;
    while (loop_cnt < TEST_LOOPS) {
        loop_cnt++;

        BoardLed_On(BOARD_LED_PIN_14);
        W25QXX_Erase_Sector(hflash, STRESS_SECTOR);
        BoardLed_Off(BOARD_LED_PIN_14);

        W25QXX_Read(hflash, s_stress_read, STRESS_ADDR, 16);
        for (int i = 0; i < 16; i++) {
            if (s_stress_read[i] != 0xFF) {
                BoardLed_Panic_Chase_Forever();
            }
        }
        BoardLed_Blink(BOARD_LED_PIN_14, 1, 100);

        BoardLed_On(BOARD_LED_PIN_15);
        W25QXX_Write(hflash, s_stress_write, STRESS_ADDR, TEST_SIZE);
        BoardLed_Off(BOARD_LED_PIN_15);

        BoardLed_On(BOARD_LED_PIN_13 | BOARD_LED_PIN_15);
        W25QXX_Read(hflash, s_stress_read, STRESS_ADDR, TEST_SIZE);
        BoardLed_Off(BOARD_LED_PIN_13 | BOARD_LED_PIN_15);

        if (memcmp(s_stress_write, s_stress_read, TEST_SIZE) != 0) {
            BoardLed_Panic_Chase_Forever();
        }

        BoardLed_Blink(BOARD_LED_PIN_13, 1, 100);

        if (loop_cnt % 5 == 0) {
            BoardLed_Blink(BOARD_LED_PIN_15, 2, 200);
        }

        HAL_Delay(500);
    }

    BoardLed_On(BOARD_LED_MASK_ALL);
    HAL_Delay(2000);
    BoardLed_Off(BOARD_LED_MASK_ALL);
    BoardLed_On(BOARD_LED_PIN_13);
}
