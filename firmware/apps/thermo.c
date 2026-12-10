/*
 * thermo.c - version 2.0.0: a DS18B20 thermometer, and the "good" update.
 *
 * Every ~1 s: start a conversion, wait 800 ms (without blocking: the
 * watchdog is kicked meanwhile), read it, check its CRC8, print it.
 *
 * Its health = "the sensor answered AND the data passed its CRC". So this
 * update only becomes permanent if the hardware it needs really works.
 *
 * Try it: unplug the DS18B20's DQ wire and push this image. It runs and
 * prints "SENSOR MISSING", but never confirms. Press RESET three times:
 * each reset uses up one trial boot, and the bootloader then rolls back.
 * (broken.c is a version that gets reset by the watchdog by itself.)
 */
#include "app.h"
#include "clock.h"
#include "ds18b20.h"
#include "gpio.h"
#include "uart.h"

#define READ_DELAY_MS (DS18B20_CONVERSION_MS + 50u)

static void print_temp(int32_t centi)
{
    uint32_t mag = (centi < 0) ? (uint32_t)(-centi) : (uint32_t)centi;
    uart_puts("[app] thermo: ");
    if (centi < 0) {
        uart_puts("-");
    }
    uart_put_u32(mag / 100u);
    uart_puts(".");
    uart_put_u32((mag / 10u) % 10u);
    uart_put_u32(mag % 10u);
    uart_puts(" C, uptime ");
    uart_put_u32(clock_millis() / 1000u);
    uart_puts(" s\r\n");
}

int main(void)
{
    app_init();
    ds18b20_init();

    int healthy = 0; /* nothing proven yet */
    int converting = 0;
    uint32_t started = 0;

    for (;;) {
        uint32_t now = clock_millis();
        if (!converting) {
            converting = (ds18b20_start() == 0);
            started = now;
            if (!converting) {
                healthy = 0;
                uart_puts("[app] thermo: SENSOR MISSING (check DQ wire + 4.7k pull-up)\r\n");
                clock_delay_ms(500); /* retry slowly; app_poll still runs */
            }
        } else if (now - started >= READ_DELAY_MS) {
            int32_t centi;
            converting = 0;
            healthy = (ds18b20_read(&centi) == 0);
            led_toggle();
            if (healthy) {
                print_temp(centi);
            } else {
                uart_puts("[app] thermo: BAD READING (CRC or range)\r\n");
            }
        }
        app_poll(healthy);
    }
}
