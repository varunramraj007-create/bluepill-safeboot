/*
 * test_ds18b20_math.c - runs on Ubuntu: CRC8 against published values,
 * temperature decoding against the datasheet's table.
 */
#include <string.h>

#include "ds18b20_math.h"
#include "test_util.h"

/* A valid scratchpad for a given raw temperature, CRC filled in. */
static void make_pad(uint8_t pad[9], uint16_t raw)
{
    const uint8_t rest[6] = {0x4B, 0x46, 0x7F, 0xFF, 0x0C, 0x10};
    pad[0] = (uint8_t)raw;
    pad[1] = (uint8_t)(raw >> 8);
    memcpy(&pad[2], rest, sizeof(rest));
    pad[8] = ds18b20_crc8(pad, 8);
}

int main(void)
{
    TEST("CRC8 matches Maxim application note 27's ROM example");
    const uint8_t rom[7] = {0x02, 0x1C, 0xB8, 0x01, 0x00, 0x00, 0x00};
    CHECK_EQ(ds18b20_crc8(rom, 7), 0xA2);

    TEST("the sensor's power-up scratchpad: CRC ok, but 85.00 C is refused");
    const uint8_t powerup[9] = {0x50, 0x05, 0x4B, 0x46, 0x7F, 0xFF, 0x0C, 0x10, 0x1C};
    CHECK_EQ(ds18b20_crc8(powerup, 9), 0);
    int32_t t = 0;
    CHECK_EQ(ds18b20_decode(powerup, &t), -1);

    TEST("datasheet table: +25.0625, -10.125, -55, +125, 0");
    uint8_t pad[9];
    make_pad(pad, 0x0191);
    CHECK_EQ(ds18b20_decode(pad, &t), 0);
    CHECK_EQ(t, 2506);
    make_pad(pad, 0xFF5E);
    CHECK_EQ(ds18b20_decode(pad, &t), 0);
    CHECK_EQ(t, -1012);
    make_pad(pad, 0xFC90);
    CHECK_EQ(ds18b20_decode(pad, &t), 0);
    CHECK_EQ(t, -5500);
    make_pad(pad, 0x07D0);
    CHECK_EQ(ds18b20_decode(pad, &t), 0);
    CHECK_EQ(t, 12500);
    make_pad(pad, 0x0000);
    CHECK_EQ(ds18b20_decode(pad, &t), 0);
    CHECK_EQ(t, 0);

    TEST("damaged byte or out-of-range value is refused");
    make_pad(pad, 0x0191);
    pad[0] ^= 0x04;
    CHECK_EQ(ds18b20_decode(pad, &t), -1);
    make_pad(pad, 0x0800); /* 128 C: impossible */
    CHECK_EQ(ds18b20_decode(pad, &t), -1);

    TEST("disconnected sensor (line stays high: all bytes 0xFF) is refused");
    memset(pad, 0xFF, sizeof(pad));
    CHECK_EQ(ds18b20_decode(pad, &t), -1);

    return TEST_SUMMARY();
}
