/*
 * blink.c - version 1.0.0: the simplest possible SafeBoot app.
 * LED blinks 4 times a second, uptime printed every 2 s.
 * Nothing can be unhealthy, so it confirms itself after 5 s.
 */
#include "app.h"
#include "clock.h"
#include "gpio.h"
#include "uart.h"

int main(void)
{
    app_init();
    uint32_t last_blink = 0;
    uint32_t last_print = 0;
    for (;;) {
        uint32_t now = clock_millis();
        if (now - last_blink >= 125u) {
            last_blink = now;
            led_toggle();
        }
        if (now - last_print >= 2000u) {
            last_print = now;
            uart_puts("[app] blink: uptime ");
            uart_put_u32(now / 1000u);
            uart_puts(" s\r\n");
        }
        app_poll(1);
    }
}
