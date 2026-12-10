/*
 * sb_client.c - request/reply over the serial port (see sb_client.h).
 */
#include "sb_client.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "serial_port.h"

#define KNOCK_INTERVAL_MS 100
#define RESET_HINT_AFTER_MS 1500

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

void sb_client_init(sb_client_t *c, int fd, int echo_text)
{
    c->fd = fd;
    c->echo_text = echo_text;
    sb_parser_init(&c->parser);
}

static int send_packet(sb_client_t *c, uint8_t cmd, const uint8_t *req, uint16_t len)
{
    uint8_t buf[SB_MAX_PACKET];
    size_t n = sb_packet_encode(cmd, req, len, buf, sizeof(buf));
    return (n == 0) ? -1 : serial_write_all(c->fd, buf, n);
}

/* Waits up to timeout_ms for a reply to cmd. Returns 0 if one arrived,
 * 1 on timeout, -1 if the port broke. */
static int wait_reply(sb_client_t *c, uint8_t cmd, uint8_t *reply,
                      uint16_t *reply_len, int timeout_ms)
{
    long deadline = now_ms() + timeout_ms;
    for (;;) {
        long left = deadline - now_ms();
        if (left <= 0) {
            return 1;
        }
        uint8_t buf[256];
        int n = serial_read_timeout(c->fd, buf, sizeof(buf), (int)left);
        if (n < 0) {
            return -1;
        }
        for (int i = 0; i < n; i++) {
            if (c->echo_text && sb_parser_idle(&c->parser) && buf[i] != SB_SOF) {
                fputc(buf[i], stderr); /* a bootloader log line, show it */
                continue;
            }
            if (!sb_parser_feed(&c->parser, buf[i])) {
                continue;
            }
            /* A late reply to an earlier request is skipped here. */
            if (c->parser.cmd == (uint8_t)(cmd | SB_REPLY_FLAG) && c->parser.len >= 1u) {
                memcpy(reply, c->parser.payload, c->parser.len);
                *reply_len = c->parser.len;
                return 0;
            }
        }
    }
}

int sb_client_request(sb_client_t *c, uint8_t cmd, const uint8_t *req,
                      uint16_t len, uint8_t *reply, uint16_t *reply_len)
{
    for (int attempt = 0; attempt < SB_RETRIES; attempt++) {
        if (send_packet(c, cmd, req, len) != 0) {
            return -1;
        }
        int rc = wait_reply(c, cmd, reply, reply_len, SB_REPLY_TIMEOUT_MS);
        if (rc <= 0) {
            return rc; /* 0 = got it, -1 = port broken */
        }
    }
    return -1;
}

int sb_client_connect(sb_client_t *c, int wait_ms, uint32_t *bl_version)
{
    /* If our app is running, this text line makes it reboot into the
     * bootloader. If the bootloader is already listening, it ignores
     * text (no 0xA5 in it). */
    static const char ask_app[] = "\r\nbootloader\r\n";
    if (serial_write_all(c->fd, (const uint8_t *)ask_app, sizeof(ask_app) - 1) != 0) {
        return -1;
    }

    long start = now_ms();
    int hinted = 0;
    while (now_ms() - start < wait_ms) {
        uint8_t reply[SB_MAX_PAYLOAD];
        uint16_t len = 0;
        if (send_packet(c, SB_CMD_HELLO, NULL, 0) != 0) {
            return -1;
        }
        int rc = wait_reply(c, SB_CMD_HELLO, reply, &len, KNOCK_INTERVAL_MS);
        if (rc < 0) {
            return -1;
        }
        if (rc == 0 && len >= 6u && reply[0] == SB_OK) {
            *bl_version = sb_get_u32(&reply[2]);
            /* We knocked several times: let the extra replies arrive, then
             * throw them away so they don't confuse the next request. */
            uint8_t junk[64];
            while (serial_read_timeout(c->fd, junk, sizeof(junk), 150) > 0) {
            }
            sb_parser_init(&c->parser);
            return 0;
        }
        if (!hinted && now_ms() - start > RESET_HINT_AFTER_MS) {
            fprintf(stderr, "No answer yet. Press RESET on the Blue Pill now.\n");
            hinted = 1;
        }
    }
    return -1;
}
