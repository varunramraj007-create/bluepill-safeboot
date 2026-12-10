/*
 * broken.c - version 2.1.0: a BAD update, on purpose.
 *
 * It starts like thermo.c, but after 1.5 s it gets stuck in a loop (the
 * kind of bug that slips through: an infinite wait on a sensor that never
 * answers). It stops kicking the watchdog, so ~2 s later the watchdog
 * resets the chip. It never reaches the 5 s needed to confirm.
 *
 * What you will see on the serial monitor:
 *   [sb] starting slot A v2.1.0 (trial 1/3)    ... stuck ... WATCHDOG reset
 *   [sb] starting slot A v2.1.0 (trial 2/3)    ... stuck ... WATCHDOG reset
 *   [sb] starting slot A v2.1.0 (trial 3/3)    ... stuck ... WATCHDOG reset
 *   [sb] new image never confirmed: ROLLED BACK
 *   [sb] starting slot B v2.0.0
 * With no human doing anything.
 */
#include "app.h"
#include "clock.h"
#include "gpio.h"
#include "uart.h"

#define BUG_AFTER_MS 1500u

int main(void)
{
    app_init();
    uint32_t start = clock_millis();
    for (;;) {
        if (clock_millis() - start >= BUG_AFTER_MS) {
            uart_puts("[app] broken: waiting for a sensor that never answers...\r\n");
            led_set(1);
            for (;;) {
                /* stuck: no app_poll(), so no watchdog kick */
            }
        }
        app_poll(1);
    }
}
