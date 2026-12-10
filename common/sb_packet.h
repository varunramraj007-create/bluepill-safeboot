/*
 * sb_packet.h - the update protocol on the serial cable.
 *
 * Every message, in both directions, is one packet:
 *
 *   +------+-----+--------+--------+---------------+--------+--------+
 *   | 0xA5 | cmd | len lo | len hi | payload (len) | crc lo | crc hi |
 *   +------+-----+--------+--------+---------------+--------+--------+
 *                 \_____________ CRC16 covers these _______/
 *
 * Linux sends a request; the bootloader answers with cmd | 0x80 and a
 * payload whose first byte is a status code. Linux waits for the answer
 * before sending the next request ("stop and wait"), so a lost or damaged
 * packet is simply sent again.
 */
#ifndef SB_PACKET_H
#define SB_PACKET_H

#include <stddef.h>
#include <stdint.h>

#define SB_SOF 0xA5u
#define SB_PROTOCOL_VERSION 1u
#define SB_MAX_CHUNK 256u                /* app bytes per DATA packet */
#define SB_MAX_PAYLOAD (4u + SB_MAX_CHUNK) /* DATA = offset + chunk */
#define SB_PACKET_OVERHEAD 6u
#define SB_MAX_PACKET (SB_MAX_PAYLOAD + SB_PACKET_OVERHEAD)

/* Requests (Linux -> bootloader) */
enum {
    SB_CMD_HELLO = 0x01,      /* -> status, protocol, bootloader version(4) */
    SB_CMD_INFO = 0x02,       /* -> status, boot state, both slots */
    SB_CMD_BEGIN = 0x03,      /* slot(1) + header(40): erase slot, start */
    SB_CMD_DATA = 0x04,       /* offset(4) + bytes: program app bytes */
    SB_CMD_END = 0x05,        /* check CRC, commit header, mark pending */
    SB_CMD_BOOT = 0x06,       /* leave update mode (reset) */
    SB_CMD_SET_ACTIVE = 0x07, /* slot(1): make a valid slot the active one */
    SB_REPLY_FLAG = 0x80
};

/* Status codes, first byte of every reply */
enum {
    SB_OK = 0,
    SB_ERR_UNKNOWN_CMD = 1,
    SB_ERR_BAD_LENGTH = 2,
    SB_ERR_BAD_SLOT = 3,      /* not 0/1, or image linked for the other slot */
    SB_ERR_SLOT_IN_USE = 4,   /* refusing to overwrite the active image */
    SB_ERR_BAD_HEADER = 5,
    SB_ERR_BAD_OFFSET = 6,    /* DATA out of order or past the end */
    SB_ERR_FLASH = 7,         /* erase/program/verify failed */
    SB_ERR_CRC = 8,           /* image CRC32 does not match the header */
    SB_ERR_NO_TRANSFER = 9,   /* DATA/END without BEGIN */
    SB_ERR_INCOMPLETE = 10,   /* END before all bytes arrived */
    SB_ERR_INVALID_IMAGE = 11 /* SET_ACTIVE on an empty/damaged slot */
};

const char *sb_status_str(uint8_t status);

/* Little-endian helpers (the protocol is little-endian everywhere). */
void sb_put_u32(uint8_t *p, uint32_t v);
uint32_t sb_get_u32(const uint8_t *p);

/* Builds a packet into out. Returns its length, or 0 if it doesn't fit. */
size_t sb_packet_encode(uint8_t cmd, const uint8_t *payload, uint16_t len,
                        uint8_t *out, size_t out_size);

/* Streaming parser: feed it bytes one at a time, as they arrive. */
typedef struct {
    int state;
    uint8_t cmd;
    uint16_t len;
    uint16_t pos;
    uint16_t crc;
    uint8_t crc_lo;
    uint32_t bad_packets; /* damaged or oversized packets seen */
    uint8_t payload[SB_MAX_PAYLOAD];
} sb_parser_t;

void sb_parser_init(sb_parser_t *p);
/* 1 if the parser is between packets: a byte other than 0xA5 arriving now
 * is plain text (e.g. a bootloader log line), not part of a packet. */
int sb_parser_idle(const sb_parser_t *p);
/* Returns 1 when a complete, CRC-checked packet is ready in
 * p->cmd / p->len / p->payload (valid until the next feed). */
int sb_parser_feed(sb_parser_t *p, uint8_t byte);

#endif /* SB_PACKET_H */
