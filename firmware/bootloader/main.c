/*
 * bootloader/main.c - SafeBoot, the first 8 KB of flash. Runs at EVERY
 * reset, before any app.
 *
 *   reset
 *     |
 *     +-- recovery button (PB0) held down? -------------------> UPDATE MODE
 *     +-- app left the "stay in update mode" magic in RAM? ---> UPDATE MODE
 *     |
 *     +-- sbflash knocks (HELLO) within 500 ms? -------------> UPDATE MODE
 *     |
 *     +-- check both slots (header + CRC32 of every byte)
 *     +-- read the boot state log, run sb_decide()
 *     +-- save the new state FIRST (trial counter!)
 *     +-- start the watchdog, jump into the chosen slot ----> the app runs
 *     |
 *     +-- nothing bootable ----------------------------------> UPDATE MODE
 *
 * UPDATE MODE: LED blinks fast, packets from sbflash go to sb_core_handle()
 * (the same code the Linux tests run), until sbflash sends BOOT.
 */
#include "board_io.h"
#include "clock.h"
#include "flash.h"
#include "gpio.h"
#include "sb_boot.h"
#include "sb_core.h"
#include "sb_image.h"
#include "sb_layout.h"
#include "sb_packet.h"
#include "system.h"
#include "uart.h"

#define BAUD 115200u
#define UPDATE_BLINK_MS 100u

static sb_core_t g_core;
static sb_parser_t g_parser;

static void log_line(const char *a, const char *b)
{
    uart_puts("[sb] ");
    uart_puts(a);
    uart_puts(b);
    uart_puts("\r\n");
}

/* Feeds one received byte to the parser; answers complete packets.
 * Returns 1 if a packet was handled. */
static int handle_byte(uint8_t byte)
{
    if (!sb_parser_feed(&g_parser, byte)) {
        return 0;
    }
    static uint8_t reply[SB_MAX_PAYLOAD];
    static uint8_t packet[SB_MAX_PACKET];
    uint16_t len = sb_core_handle(&g_core, g_parser.cmd, g_parser.payload,
                                  g_parser.len, reply);
    size_t n = sb_packet_encode((uint8_t)(g_parser.cmd | SB_REPLY_FLAG), reply,
                                len, packet, sizeof(packet));
    uart_write(packet, n);
    return 1;
}

static void update_mode(const char *why) __attribute__((noreturn));
static void update_mode(const char *why)
{
    log_line("update mode: ", why);
    buzzer_beep(60, 0, 1); /* one short beep */
    uint32_t last_blink = clock_millis();
    for (;;) {
        uint8_t byte;
        if (uart_try_read(&byte)) {
            handle_byte(byte);
        }
        if (g_core.boot_requested) {
            log_line("rebooting", "");
            uart_flush();
            system_reset(); /* next time round we boot normally */
        }
        if (clock_millis() - last_blink >= UPDATE_BLINK_MS) {
            last_blink = clock_millis();
            led_toggle();
        }
    }
}

/* Listen for a HELLO from sbflash for a short moment after reset. */
static int knocked(void)
{
    uint32_t start = clock_millis();
    while (clock_millis() - start < SB_KNOCK_WINDOW_MS) {
        uint8_t byte;
        if (uart_try_read(&byte) && handle_byte(byte)) {
            return 1;
        }
    }
    return 0;
}

/* Last line of defence before jumping: does the vector table make sense? */
static int vector_table_ok(int slot)
{
    const uint32_t *vt = (const uint32_t *)sb_slot_app_addr(slot);
    uint32_t sp = vt[0];
    uint32_t pc = vt[1];
    uint32_t start = sb_slot_app_addr(slot);
    return sp > SB_RAM_BASE && sp <= SB_SHARED_RAM_ADDR && (pc & 1u) &&
           pc > start && pc < start + SB_APP_MAX_SIZE;
}

static void boot_or_return(void)
{
    int valid[SB_SLOT_COUNT];
    uint32_t version[SB_SLOT_COUNT] = {0, 0};
    for (int s = 0; s < SB_SLOT_COUNT; s++) {
        sb_image_header_t h;
        valid[s] = sb_slot_verify(&g_flash, s, &h) && vector_table_ok(s);
        version[s] = valid[s] ? h.version : 0u;
    }

    sb_state_t state;
    int have = sb_state_load(&g_flash, &state);
    sb_decision_t d;
    sb_decide(have ? &state : NULL, valid, version, &d);
    log_line(d.reason, "");
    if (d.rolled_back) {
        buzzer_beep(80, 120, 3); /* three short beeps: "I saved you" */
    }
    if (d.slot < 0) {
        return;
    }

    /* The trial counter MUST be in flash before the new image runs:
     * if it crashes, the next reset has to know it already had a go. */
    if (d.state_changed && sb_state_save(&g_flash, &d.new_state) != 0) {
        log_line("cannot save boot state", "");
        return;
    }

    uart_puts("[sb] starting slot ");
    uart_puts(d.slot == 0 ? "A" : "B");
    uart_puts(" v");
    uart_put_version(version[d.slot]);
    if (d.trial) {
        uart_puts(" (trial ");
        uart_put_u32(d.new_state.attempts);
        uart_puts("/");
        uart_put_u32(SB_MAX_TRIAL_BOOTS);
        uart_puts(")");
    }
    uart_puts("\r\n");

    /* Leave the hardware as the app expects to find it after a reset. */
    led_set(0);
    uart_deinit();
    clock_stop_systick();
    watchdog_start(SB_WATCHDOG_MS); /* from here on, the app must kick it */
    system_jump(sb_slot_app_addr(d.slot));
}

int main(void)
{
    clock_init_hsi_8mhz();
    gpio_enable_ports();
    led_init();
    led_set(1);
    board_io_init();
    uart_init(BAUD);
    sb_core_init(&g_core, &g_flash);
    sb_parser_init(&g_parser);

    uart_puts("\r\n[sb] SafeBoot ");
    uart_put_version(SB_BOOTLOADER_VERSION);
    uart_puts(", reset by ");
    uart_puts(system_reset_reason());
    uart_puts("\r\n");

    /* The last resort: works even if both slots hold firmware that
     * hangs before it could listen for "bootloader". */
    if (button_is_pressed()) {
        update_mode("recovery button held");
    }
    if (SHARED_MAGIC == SB_ENTER_UPDATE_MAGIC) {
        SHARED_MAGIC = 0; /* one-shot */
        update_mode("requested by the app");
    }
    if (knocked()) {
        update_mode("sbflash knocked");
    }
    boot_or_return();
    update_mode("nothing to boot");
}
