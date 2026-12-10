/*
 * sb_packet.c - encode packets and parse them byte by byte.
 *
 * The parser ignores everything until it sees 0xA5, so text printed by the
 * board (bootloader log lines, an app's output) never confuses it.
 */
#include "sb_packet.h"

#include "sb_crc.h"

enum { WAIT_SOF, GET_CMD, GET_LEN_LO, GET_LEN_HI, GET_PAYLOAD, GET_CRC_LO, GET_CRC_HI };

const char *sb_status_str(uint8_t status)
{
    switch (status) {
    case SB_OK: return "ok";
    case SB_ERR_UNKNOWN_CMD: return "unknown command";
    case SB_ERR_BAD_LENGTH: return "bad length";
    case SB_ERR_BAD_SLOT: return "wrong slot for this image";
    case SB_ERR_SLOT_IN_USE: return "slot holds the active image";
    case SB_ERR_BAD_HEADER: return "bad image header";
    case SB_ERR_BAD_OFFSET: return "data out of order";
    case SB_ERR_FLASH: return "flash write failed";
    case SB_ERR_CRC: return "image CRC mismatch";
    case SB_ERR_NO_TRANSFER: return "no transfer in progress";
    case SB_ERR_INCOMPLETE: return "image incomplete";
    case SB_ERR_INVALID_IMAGE: return "slot has no valid image";
    }
    return "unknown status";
}

void sb_put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

uint32_t sb_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

size_t sb_packet_encode(uint8_t cmd, const uint8_t *payload, uint16_t len,
                        uint8_t *out, size_t out_size)
{
    size_t total = (size_t)len + SB_PACKET_OVERHEAD;
    if (len > SB_MAX_PAYLOAD || out_size < total) {
        return 0;
    }
    out[0] = SB_SOF;
    out[1] = cmd;
    out[2] = (uint8_t)len;
    out[3] = (uint8_t)(len >> 8);
    for (uint16_t i = 0; i < len; i++) {
        out[4 + i] = payload[i];
    }
    uint16_t crc = sb_crc16_update(SB_CRC16_INIT, &out[1], (size_t)len + 3u);
    out[4 + len] = (uint8_t)crc;
    out[5 + len] = (uint8_t)(crc >> 8);
    return total;
}

void sb_parser_init(sb_parser_t *p)
{
    p->state = WAIT_SOF;
    p->bad_packets = 0;
}

int sb_parser_idle(const sb_parser_t *p)
{
    return p->state == WAIT_SOF;
}

int sb_parser_feed(sb_parser_t *p, uint8_t byte)
{
    switch (p->state) {
    case WAIT_SOF:
        if (byte == SB_SOF) {
            p->state = GET_CMD;
        }
        return 0;
    case GET_CMD:
        p->cmd = byte;
        p->crc = sb_crc16_update(SB_CRC16_INIT, &byte, 1);
        p->state = GET_LEN_LO;
        return 0;
    case GET_LEN_LO:
        p->len = byte;
        p->crc = sb_crc16_update(p->crc, &byte, 1);
        p->state = GET_LEN_HI;
        return 0;
    case GET_LEN_HI:
        p->len |= (uint16_t)((uint16_t)byte << 8);
        p->crc = sb_crc16_update(p->crc, &byte, 1);
        if (p->len > SB_MAX_PAYLOAD) {
            p->bad_packets++;
            p->state = WAIT_SOF;
            return 0;
        }
        p->pos = 0;
        p->state = (p->len > 0u) ? GET_PAYLOAD : GET_CRC_LO;
        return 0;
    case GET_PAYLOAD:
        p->payload[p->pos++] = byte;
        p->crc = sb_crc16_update(p->crc, &byte, 1);
        if (p->pos == p->len) {
            p->state = GET_CRC_LO;
        }
        return 0;
    case GET_CRC_LO:
        p->crc_lo = byte;
        p->state = GET_CRC_HI;
        return 0;
    case GET_CRC_HI: {
        uint16_t received = (uint16_t)(p->crc_lo | ((uint16_t)byte << 8));
        p->state = WAIT_SOF;
        if (received != p->crc) {
            p->bad_packets++;
            return 0;
        }
        return 1;
    }
    default:
        p->state = WAIT_SOF;
        return 0;
    }
}
