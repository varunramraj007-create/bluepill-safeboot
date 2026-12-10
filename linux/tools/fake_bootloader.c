/*
 * fake_bootloader - a pretend Blue Pill, so sbflash can be tested with no
 * hardware at all.
 *
 * It creates a pseudo-terminal (a pair of connected fake serial ports),
 * prints the name of one end (e.g. /dev/pts/5) and acts as the bootloader
 * on the other end. Inside it runs the REAL bootloader code from common/
 * (sb_core.c, sb_boot.c, sb_image.c) on a simulated flash.
 *
 *   fake_bootloader --flash /tmp/flash.bin [--app-confirms no] [--link PATH]
 *
 * When sbflash sends BOOT, the fake runs the real boot decision and prints
 * it. Then it plays the app: with --app-confirms yes (the default) the app
 * confirms itself, with "no" it never does (like a broken update), so you
 * can watch the rollback happen. Afterwards it is back in update mode, as
 * if the app had been asked to reboot into the bootloader.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "flash_sim.h"
#include "sb_boot.h"
#include "sb_core.h"
#include "sb_image.h"
#include "sb_packet.h"
#include "serial_port.h"

static volatile sig_atomic_t g_stop;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

/* What the real bootloader does after a reset (firmware/bootloader/main.c),
 * minus the jump. */
static void simulate_reset(const sb_flash_t *f, int app_confirms)
{
    int valid[SB_SLOT_COUNT];
    uint32_t version[SB_SLOT_COUNT] = {0, 0};
    for (int s = 0; s < SB_SLOT_COUNT; s++) {
        sb_image_header_t h;
        valid[s] = sb_slot_verify(f, s, &h);
        if (valid[s]) {
            version[s] = h.version;
        }
    }
    sb_state_t st;
    int have = sb_state_load(f, &st);
    sb_decision_t d;
    sb_decide(have ? &st : NULL, valid, version, &d);
    if (d.state_changed && sb_state_save(f, &d.new_state) != 0) {
        printf("[fake] ERROR: could not save boot state\n");
    }

    if (d.slot < 0) {
        printf("[fake] reset: %s\n", d.reason);
    } else if (d.trial) {
        printf("[fake] reset: booting slot %c (trial %u/%u): %s\n",
               sb_slot_letter(d.slot), d.new_state.attempts, SB_MAX_TRIAL_BOOTS,
               d.reason);
    } else {
        printf("[fake] reset: booting slot %c: %s\n", sb_slot_letter(d.slot), d.reason);
    }

    if (d.slot >= 0 && app_confirms) {
        int rc = sb_confirm(f, d.slot);
        printf("[fake] app in slot %c: %s\n", sb_slot_letter(d.slot),
               rc == 1 ? "self-test passed, CONFIRMED" : rc == 0 ? "already confirmed"
                                                              : "confirm FAILED");
    } else if (d.slot >= 0) {
        printf("[fake] app in slot %c: hangs, never confirms (watchdog resets it)\n",
               sb_slot_letter(d.slot));
    }
    printf("[fake] back in update mode\n");
    fflush(stdout);
}

static int open_pty(char *slave_name, size_t len, int *slave_fd)
{
    int master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0 ||
        ptsname_r(master, slave_name, len) != 0) {
        return -1;
    }
    /* Keep one handle on the slave end open ourselves: otherwise the
     * master reads EIO every time sbflash exits. */
    *slave_fd = serial_open(slave_name);
    if (*slave_fd < 0) {
        return -1;
    }
    struct termios tio;
    tcgetattr(master, &tio);
    cfmakeraw(&tio);
    tcsetattr(master, TCSANOW, &tio);
    return master;
}

int main(int argc, char **argv)
{
    const char *flash_path = NULL;
    const char *link_path = NULL;
    int app_confirms = 1;

    for (int i = 1; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--flash") == 0) {
            flash_path = argv[i + 1];
        } else if (strcmp(argv[i], "--link") == 0) {
            link_path = argv[i + 1];
        } else if (strcmp(argv[i], "--app-confirms") == 0) {
            app_confirms = strcmp(argv[i + 1], "no") != 0;
        }
    }
    if (flash_path == NULL) {
        fprintf(stderr, "usage: fake_bootloader --flash FILE [--app-confirms yes|no] [--link PATH]\n");
        return 2;
    }

    const sb_flash_t *flash = flash_sim_init();
    if (flash_sim_attach_file(flash_path) != 0) {
        fprintf(stderr, "cannot use flash file %s\n", flash_path);
        return 1;
    }

    char slave[128];
    int slave_fd;
    int master = open_pty(slave, sizeof(slave), &slave_fd);
    if (master < 0) {
        perror("pseudo-terminal");
        return 1;
    }
    if (link_path != NULL) {
        unlink(link_path);
        if (symlink(slave, link_path) != 0) {
            perror(link_path);
            return 1;
        }
    }
    printf("%s\n", slave);
    fflush(stdout);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    sb_core_t core;
    sb_core_init(&core, flash);
    sb_parser_t parser;
    sb_parser_init(&parser);

    while (!g_stop) {
        uint8_t buf[512];
        int n = serial_read_timeout(master, buf, sizeof(buf), 200);
        if (n < 0) {
            break;
        }
        for (int i = 0; i < n; i++) {
            if (!sb_parser_feed(&parser, buf[i])) {
                continue;
            }
            uint8_t reply[SB_MAX_PAYLOAD];
            uint16_t rlen = sb_core_handle(&core, parser.cmd, parser.payload,
                                           parser.len, reply);
            uint8_t pkt[SB_MAX_PACKET];
            size_t plen = sb_packet_encode((uint8_t)(parser.cmd | SB_REPLY_FLAG),
                                           reply, rlen, pkt, sizeof(pkt));
            serial_write_all(master, pkt, plen);
            if (core.boot_requested) {
                simulate_reset(flash, app_confirms);
                sb_core_init(&core, flash);
            }
        }
    }
    if (link_path != NULL) {
        unlink(link_path);
    }
    close(slave_fd);
    close(master);
    return 0;
}
