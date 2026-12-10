/*
 * sb_client.h - the Linux end of the update protocol: send a request,
 * wait for the matching reply, retry if nothing comes back.
 */
#ifndef SB_CLIENT_H
#define SB_CLIENT_H

#include <stdint.h>

#include "sb_packet.h"

typedef struct {
    int fd;
    int echo_text;  /* print plain text from the board (log lines) */
    sb_parser_t parser;
} sb_client_t;

#define SB_REPLY_TIMEOUT_MS 1500 /* page erases take ~20 ms each, 27 pages */
#define SB_RETRIES 3

void sb_client_init(sb_client_t *c, int fd, int echo_text);

/* Sends a request and waits for its reply. Returns 0 when a reply arrived
 * (the status is reply[0]), -1 if none came after all retries. */
int sb_client_request(sb_client_t *c, uint8_t cmd, const uint8_t *req,
                      uint16_t len, uint8_t *reply, uint16_t *reply_len);

/* Get the board into update mode: asks a running app to reboot into the
 * bootloader, then knocks (HELLO) until the bootloader answers.
 * Returns 0 and the bootloader version, or -1 after wait_ms. */
int sb_client_connect(sb_client_t *c, int wait_ms, uint32_t *bl_version);

#endif /* SB_CLIENT_H */
