/*
 * ds18b20_math.c - see ds18b20_math.h.
 */
#include "ds18b20_math.h"

#define POWER_UP_RAW 0x0550 /* 85.0 °C: the reset value of the register */

uint8_t ds18b20_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t byte = data[i];
        for (int bit = 0; bit < 8; bit++) {
            uint8_t mix = (uint8_t)((crc ^ byte) & 1u);
            crc >>= 1;
            if (mix) {
                crc ^= 0x8Cu; /* 0x31 reflected */
            }
            byte >>= 1;
        }
    }
    return crc;
}

int ds18b20_decode(const uint8_t scratchpad[DS18B20_SCRATCHPAD_LEN],
                   int32_t *centi_celsius)
{
    if (ds18b20_crc8(scratchpad, DS18B20_SCRATCHPAD_LEN) != 0u) {
        return -1;
    }
    /* Bytes 0,1 = temperature, signed, in 1/16 °C (12-bit mode). */
    int16_t raw = (int16_t)((uint16_t)scratchpad[0] | ((uint16_t)scratchpad[1] << 8));
    if (raw == POWER_UP_RAW) {
        return -1;
    }
    int32_t centi = (int32_t)raw * 100 / 16;
    if (centi < -5500 || centi > 12500) {
        return -1;
    }
    *centi_celsius = centi;
    return 0;
}
