/*
 * board_io.c - recovery button and buzzer (see board_io.h).
 */
#include "board_io.h"

#include "clock.h"
#include "gpio.h"
#include "stm32f103.h"

#define DEBOUNCE_READS 5u

void board_io_init(void)
{
    gpio_config(BUTTON_PORT, BUTTON_PIN, GPIO_CFG_INPUT_PULL);
    gpio_write(BUTTON_PORT, BUTTON_PIN, 1); /* ODR=1 selects pull-UP */
    gpio_config(BUZZER_PORT, BUZZER_PIN, GPIO_CFG_OUTPUT);
    gpio_write(BUZZER_PORT, BUZZER_PIN, 0); /* transistor off = silent */
}

int button_is_pressed(void)
{
    /* Pressed = pin pulled to GND = reads 0. A bouncing contact or noise
     * gives a mix of 0s and 1s, so insist on 5 zeros in a row. */
    for (unsigned i = 0; i < DEBOUNCE_READS; i++) {
        if ((GPIO_IDR(BUTTON_PORT) >> BUTTON_PIN) & 1u) {
            return 0;
        }
        clock_delay_ms(1);
    }
    return 1;
}

void buzzer_beep(uint32_t on_ms, uint32_t off_ms, unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        gpio_write(BUZZER_PORT, BUZZER_PIN, 1);
        clock_delay_ms(on_ms);
        gpio_write(BUZZER_PORT, BUZZER_PIN, 0);
        clock_delay_ms(off_ms);
    }
}
