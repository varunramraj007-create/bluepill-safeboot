/*
 * app.c - the SafeBoot duties shared by every app (see app.h).
 */
#include "app.h"

#include "board_io.h"
#include "clock.h"
#include "flash.h"
#include "gpio.h"
#include "sb_boot.h"
#include "sb_image.h"
#include "system.h"
#include "uart.h"

#ifndef APP_NAME
#define APP_NAME "app"
#endif
#ifndef APP_VERSION
#define APP_VERSION "0.0.0"
#endif

#define BAUD 115200u
#define LINE_MAX 32

extern void (*const vector_table[])(void); /* startup.c: our own table */

static uint32_t g_healthy_since;
static int g_confirm_done;
static char g_line[LINE_MAX];
static unsigned g_line_len;

int app_slot(void)
{
    /* The linker put our vector table at the start of our slot's app
     * area, so its address tells us which slot we are running from. */
    return sb_slot_of_app_addr((uint32_t)vector_table);
}

static void say(const char *a, const char *b)
{
    uart_puts("[app] ");
    uart_puts(a);
    uart_puts(b);
    uart_puts("\r\n");
}

void app_init(void)
{
    clock_init_72mhz();
    gpio_enable_ports();
    led_init();
    board_io_init();
    uart_init(BAUD);
    watchdog_kick();

    uart_puts("[app] " APP_NAME " v" APP_VERSION " running from slot ");
    uart_puts(app_slot() == 0 ? "A" : "B");
    uart_puts(clock_on_crystal() ? ", 72 MHz\r\n" : ", 8 MHz (no crystal?)\r\n");
    g_healthy_since = clock_millis();
}

static void reboot_into_bootloader(void)
{
    say("rebooting into the bootloader for an update", "");
    uart_flush();
    SHARED_MAGIC = SB_ENTER_UPDATE_MAGIC; /* survives the reset */
    system_reset();
}

static void handle_line(const char *line)
{
    const char *a = line;
    const char *b;
    /* tiny strcmp, no C library here */
    for (b = "bootloader"; *a && *a == *b; a++, b++) {
    }
    if (*a == '\0' && *b == '\0') {
        reboot_into_bootloader();
    }
}

static void poll_serial(void)
{
    uint8_t c;
    while (uart_try_read(&c)) {
        if (c == '\r' || c == '\n') {
            g_line[g_line_len] = '\0';
            if (g_line_len > 0u) {
                handle_line(g_line);
            }
            g_line_len = 0;
        } else if (g_line_len < LINE_MAX - 1u) {
            g_line[g_line_len++] = (char)c;
        } else {
            g_line_len = 0; /* too long: junk (e.g. a HELLO packet) */
        }
    }
}

static void poll_confirm(int healthy)
{
    if (g_confirm_done) {
        return;
    }
    if (!healthy) {
        g_healthy_since = clock_millis(); /* health lost: start counting again */
        return;
    }
    if (clock_millis() - g_healthy_since < SB_CONFIRM_AFTER_MS) {
        return;
    }
    int rc = sb_confirm(&g_flash, app_slot());
    g_confirm_done = 1;
    if (rc == 1) {
        say("healthy for 5 s: CONFIRMED, this image is now the active one", "");
        buzzer_beep(400, 0, 1); /* one long beep = "I'm the good one now" */
    } else if (rc == 0) {
        say("already the confirmed image", "");
    } else {
        say("confirm FAILED (flash error)", "");
    }
}

void app_poll(int healthy)
{
    watchdog_kick();
    poll_serial();
    poll_confirm(healthy);
}
