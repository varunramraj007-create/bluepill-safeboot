/*
 * sbflash - update a Blue Pill running the SafeBoot bootloader.
 *
 *   sbflash info                       show both slots and the boot state
 *   sbflash update app.A.sbi app.B.sbi send the right one, then boot it
 *   sbflash use A|B                    make a valid slot the active one
 *   sbflash boot                       leave update mode
 *   sbflash monitor                    print what the board says
 *
 * Options (before the command):
 *   -p PORT   serial port (default $SBFLASH_PORT, else /dev/ttyUSB0)
 *   -w MS     how long to wait for the bootloader (default 10000)
 *   -s        stay in update mode afterwards (don't boot)
 *   -q        don't show the board's log lines
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "image_file.h"
#include "sb_client.h"
#include "sb_core.h"
#include "serial_port.h"

typedef struct {
    const char *port;
    int wait_ms;
    int stay;
    int quiet;
} options_t;

static volatile sig_atomic_t g_stop;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void usage(void)
{
    fprintf(stderr,
            "usage: sbflash [-p PORT] [-w MS] [-s] [-q] COMMAND\n"
            "commands:\n"
            "  info                     show slots and boot state\n"
            "  update IMAGE [IMAGE2]    send the image for the free slot, boot it\n"
            "  use A|B                  make slot A or B the active image\n"
            "  boot                     leave update mode\n"
            "  monitor                  print the board's output (Ctrl-C quits)\n");
}

static char slot_char(uint8_t s)
{
    return sb_slot_letter(s < SB_SLOT_COUNT ? (int)s : -1);
}

/* ---- info --------------------------------------------------------- */

typedef struct {
    int have_state;
    uint8_t active, pending, attempts, failed;
    int valid[SB_SLOT_COUNT];
    uint32_t version[SB_SLOT_COUNT];
    uint32_t size[SB_SLOT_COUNT];
    char name[SB_SLOT_COUNT][SB_NAME_LEN + 1];
} board_info_t;

static int get_info(sb_client_t *c, board_info_t *bi)
{
    uint8_t r[SB_MAX_PAYLOAD];
    uint16_t len;
    if (sb_client_request(c, SB_CMD_INFO, NULL, 0, r, &len) != 0 ||
        r[0] != SB_OK || len < SB_INFO_REPLY_LEN) {
        fprintf(stderr, "error: no valid INFO reply\n");
        return -1;
    }
    bi->have_state = r[SB_INFO_HAVE_STATE];
    bi->active = r[SB_INFO_ACTIVE];
    bi->pending = r[SB_INFO_PENDING];
    bi->attempts = r[SB_INFO_ATTEMPTS];
    bi->failed = r[SB_INFO_FAILED];
    for (int s = 0; s < SB_SLOT_COUNT; s++) {
        const uint8_t *p = &r[SB_INFO_SLOTS + (unsigned)s * SB_INFO_SLOT_LEN];
        bi->valid[s] = p[0];
        bi->version[s] = sb_get_u32(&p[1]);
        bi->size[s] = sb_get_u32(&p[5]);
        memcpy(bi->name[s], &p[9], SB_NAME_LEN);
        bi->name[s][SB_NAME_LEN] = '\0';
    }
    return 0;
}

static void print_info(const board_info_t *bi)
{
    printf("Boot state : %s active=%c pending=%c attempts=%u failed=%c\n",
           bi->have_state ? "" : "(no record yet)", slot_char(bi->active),
           slot_char(bi->pending), bi->attempts, slot_char(bi->failed));
    for (int s = 0; s < SB_SLOT_COUNT; s++) {
        printf("Slot %c     : ", sb_slot_letter(s));
        if (!bi->valid[s]) {
            printf("empty\n");
            continue;
        }
        char v[16];
        version_format(bi->version[s], v, sizeof(v));
        printf("%-15s %-8s %6u bytes%s%s%s\n", bi->name[s], v, (unsigned)bi->size[s],
               bi->active == s ? "  <- active" : "",
               bi->pending == s ? "  <- pending (on trial)" : "",
               bi->failed == s ? "  <- FAILED its trial" : "");
    }
}

/* ---- update -------------------------------------------------------- */

static int simple_request(sb_client_t *c, uint8_t cmd, const uint8_t *req,
                          uint16_t len, const char *what)
{
    uint8_t r[SB_MAX_PAYLOAD];
    uint16_t rlen;
    if (sb_client_request(c, cmd, req, len, r, &rlen) != 0) {
        fprintf(stderr, "\nerror: %s: no reply from the board\n", what);
        return -1;
    }
    if (r[0] != SB_OK) {
        fprintf(stderr, "\nerror: %s: %s\n", what, sb_status_str(r[0]));
        return -1;
    }
    return 0;
}

/* The slot we may write: never the active one. */
static int choose_target(const board_info_t *bi)
{
    if (bi->active < SB_SLOT_COUNT && bi->valid[bi->active]) {
        return 1 - bi->active;
    }
    return -1; /* no active image: either slot is fine */
}

static int send_image(sb_client_t *c, int slot, const image_file_t *img)
{
    uint8_t req[SB_MAX_PAYLOAD];
    req[0] = (uint8_t)slot;
    memcpy(&req[1], &img->hdr, SB_HEADER_SIZE);
    printf("Erasing slot %c...\n", sb_slot_letter(slot));
    if (simple_request(c, SB_CMD_BEGIN, req, (uint16_t)(1u + SB_HEADER_SIZE), "BEGIN") != 0) {
        return -1;
    }
    for (uint32_t off = 0; off < img->hdr.size; off += SB_MAX_CHUNK) {
        uint32_t n = img->hdr.size - off;
        if (n > SB_MAX_CHUNK) {
            n = SB_MAX_CHUNK;
        }
        sb_put_u32(req, off);
        memcpy(&req[4], &img->data[off], n);
        if (simple_request(c, SB_CMD_DATA, req, (uint16_t)(4u + n), "DATA") != 0) {
            return -1;
        }
        unsigned pct = (unsigned)((off + n) * 100u / img->hdr.size);
        printf("\rWriting    [%-40.*s] %3u%%", (int)(pct * 40u / 100u),
               "########################################", pct);
        fflush(stdout);
    }
    printf("\nVerifying CRC32 and committing...\n");
    return simple_request(c, SB_CMD_END, NULL, 0, "END");
}

static int cmd_update(sb_client_t *c, int nfiles, char **files)
{
    image_file_t imgs[2];
    int loaded = 0;
    int rc = 1;
    char err[256];

    for (; loaded < nfiles; loaded++) {
        if (image_file_load(files[loaded], &imgs[loaded], err, sizeof(err)) != 0) {
            fprintf(stderr, "error: %s\n", err);
            goto out;
        }
    }

    board_info_t bi;
    if (get_info(c, &bi) != 0) {
        goto out;
    }
    print_info(&bi);

    int target = choose_target(&bi);
    const image_file_t *pick = NULL;
    for (int i = 0; i < loaded && pick == NULL; i++) {
        int s = sb_slot_of_app_addr(imgs[i].hdr.load_addr);
        if (target < 0 || s == target) {
            pick = &imgs[i];
            target = s;
        }
    }
    if (pick == NULL) {
        fprintf(stderr,
                "error: slot %c holds the running firmware, so the new one must go\n"
                "       into slot %c, but no image you gave was built for slot %c.\n"
                "       Pass the slot %c build too (e.g. app.%c.sbi).\n",
                slot_char(bi.active), sb_slot_letter(target), sb_slot_letter(target),
                sb_slot_letter(target), sb_slot_letter(target));
        goto out;
    }

    char v[16];
    version_format(pick->hdr.version, v, sizeof(v));
    printf("Sending %s %s (%u bytes) to slot %c\n", pick->hdr.name, v,
           (unsigned)pick->hdr.size, sb_slot_letter(target));
    if (send_image(c, target, pick) != 0) {
        goto out;
    }
    printf("Done. Slot %c is now PENDING: it gets %u trial boots to confirm itself,\n"
           "otherwise the bootloader rolls back to the previous image.\n",
           sb_slot_letter(target), SB_MAX_TRIAL_BOOTS);
    rc = 0;
out:
    for (int i = 0; i < loaded; i++) {
        image_file_free(&imgs[i]);
    }
    return rc;
}

/* ---- monitor -------------------------------------------------------- */

static int cmd_monitor(int fd)
{
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    fprintf(stderr, "Monitoring (Ctrl-C to quit)...\n");
    while (!g_stop) {
        uint8_t buf[256];
        int n = serial_read_timeout(fd, buf, sizeof(buf), 200);
        if (n < 0) {
            fprintf(stderr, "serial port closed\n");
            return 1;
        }
        fwrite(buf, 1, (size_t)n, stdout);
        fflush(stdout);
    }
    return 0;
}

/* ---- main ------------------------------------------------------------ */

static int parse_options(int argc, char **argv, options_t *o)
{
    const char *env = getenv("SBFLASH_PORT");
    o->port = env ? env : "/dev/ttyUSB0";
    o->wait_ms = 10000;
    o->stay = 0;
    o->quiet = 0;
    int opt;
    while ((opt = getopt(argc, argv, "p:w:sqh")) != -1) {
        switch (opt) {
        case 'p': o->port = optarg; break;
        case 'w': o->wait_ms = atoi(optarg); break;
        case 's': o->stay = 1; break;
        case 'q': o->quiet = 1; break;
        default: return -1;
        }
    }
    return (optind < argc) ? 0 : -1;
}

static int run_command(sb_client_t *c, const options_t *o, int argc, char **argv)
{
    const char *cmd = argv[0];
    int rc;
    if (strcmp(cmd, "info") == 0) {
        board_info_t bi;
        rc = (get_info(c, &bi) == 0) ? (print_info(&bi), 0) : 1;
    } else if (strcmp(cmd, "update") == 0 && (argc == 2 || argc == 3)) {
        rc = cmd_update(c, argc - 1, argv + 1);
    } else if (strcmp(cmd, "use") == 0 && argc == 2 &&
               (argv[1][0] == 'A' || argv[1][0] == 'B') && argv[1][1] == '\0') {
        uint8_t slot = (uint8_t)(argv[1][0] - 'A');
        rc = simple_request(c, SB_CMD_SET_ACTIVE, &slot, 1, "SET_ACTIVE") ? 1 : 0;
        if (rc == 0) {
            printf("Slot %s is now the active image.\n", argv[1]);
        }
    } else if (strcmp(cmd, "boot") == 0) {
        rc = 0; /* the boot happens below */
    } else {
        usage();
        return 2;
    }
    if (rc == 0 && !o->stay) {
        rc = simple_request(c, SB_CMD_BOOT, NULL, 0, "BOOT") ? 1 : 0;
        if (rc == 0) {
            printf("Board is booting. Watch it with: sbflash -p %s monitor\n", o->port);
        }
    }
    return rc;
}

int main(int argc, char **argv)
{
    options_t o;
    if (parse_options(argc, argv, &o) != 0) {
        usage();
        return 2;
    }
    int fd = serial_open(o.port);
    if (fd < 0) {
        fprintf(stderr, "error: cannot open %s: %s\n", o.port, strerror(errno));
        if (errno == EACCES) {
            fprintf(stderr, "hint: sudo usermod -aG dialout $USER, then log out and in\n");
        }
        return 1;
    }
    argc -= optind;
    argv += optind;
    if (strcmp(argv[0], "monitor") == 0) {
        int rc = cmd_monitor(fd);
        close(fd);
        return rc;
    }

    sb_client_t c;
    sb_client_init(&c, fd, !o.quiet);
    uint32_t blv;
    if (sb_client_connect(&c, o.wait_ms, &blv) != 0) {
        fprintf(stderr, "error: no answer from the SafeBoot bootloader on %s\n", o.port);
        close(fd);
        return 1;
    }
    char v[16];
    version_format(blv, v, sizeof(v));
    printf("Connected to SafeBoot bootloader %s on %s\n", v, o.port);

    int rc = run_command(&c, &o, argc, argv);
    close(fd);
    return rc;
}
