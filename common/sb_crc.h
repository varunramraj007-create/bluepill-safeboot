/*
 * sb_crc.h - two checksums.
 *
 * CRC16-CCITT protects each small packet on the serial cable.
 * CRC32 (the same one zip and Ethernet use) protects a whole firmware
 * image and each boot-state record.
 */
#ifndef SB_CRC_H
#define SB_CRC_H

#include <stddef.h>
#include <stdint.h>

/* CRC16-CCITT ("FALSE" variant): poly 0x1021, start 0xFFFF.
 * Check value: "123456789" -> 0x29B1. Pass 0xFFFF as crc to start. */
uint16_t sb_crc16_update(uint16_t crc, const uint8_t *data, size_t len);
#define SB_CRC16_INIT 0xFFFFu

/* CRC32 (IEEE 802.3). Check value: "123456789" -> 0xCBF43926.
 * Start with crc = 0; you can feed the data in pieces:
 *   c = sb_crc32_update(0, part1, n1); c = sb_crc32_update(c, part2, n2); */
uint32_t sb_crc32_update(uint32_t crc, const uint8_t *data, size_t len);

#endif /* SB_CRC_H */
