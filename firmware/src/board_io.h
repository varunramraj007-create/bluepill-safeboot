/*
 * board_io.h - the two new cheap parts that give SafeBoot a body:
 *
 *   RECOVERY BUTTON  PB0 -> tactile button -> GND (internal pull-up).
 *                    Hold it while pressing RESET: the bootloader stays in
 *                    update mode whatever firmware is installed. The
 *                    "last resort" every real product has.
 *
 *   BUZZER           PB1 -> 1 kΩ -> base of an NPN transistor (BC547 or
 *                    2N2222); active buzzer between 3.3V/5V and collector;
 *                    emitter to GND. (A GPIO pin can't power a buzzer
 *                    directly: the transistor switches it.)
 *
 * Beep language:
 *   1 short    entering update mode
 *   1 long     an app confirmed itself
 *   3 short    ROLLBACK happened
 */
#ifndef BOARD_IO_H
#define BOARD_IO_H

#include <stdint.h>

#define BUTTON_PORT GPIOB_BASE
#define BUTTON_PIN 0u
#define BUZZER_PORT GPIOB_BASE
#define BUZZER_PIN 1u

void board_io_init(void);      /* after gpio_enable_ports() */
int button_is_pressed(void);   /* debounced: must read "pressed" 5 times */
void buzzer_beep(uint32_t on_ms, uint32_t off_ms, unsigned count);

#endif /* BOARD_IO_H */
