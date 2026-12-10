/*
 * sb_crc.c - bit-by-bit CRCs. No lookup tables: smaller code, which
 * matters in an 8 KB bootloader. CRC32 of a full 26 KB slot takes about
 * 25 ms at 8 MHz, done once per boot. Fast enough.
 */
#include "sb_crc.h"

uint16_t sb_crc16_update(uint16_t crc, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint32_t sb_crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
    /* The standard CRC32 starts at 0xFFFFFFFF and inverts at the end.
     * Inverting on the way in and out lets the caller start from 0 and
     * continue from any previous result. */
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
        }
    }
    return ~crc;
}
