/*
 * ds18b20_math.h - the pure maths of the DS18B20, no hardware, so it is
 * unit-tested on Ubuntu (firmware/tests/test_ds18b20_math.c).
 */
#ifndef DS18B20_MATH_H
#define DS18B20_MATH_H

#include <stddef.h>
#include <stdint.h>

#define DS18B20_SCRATCHPAD_LEN 9

/* Dallas/Maxim CRC8 (poly x^8+x^5+x^4+1). Over all 9 scratchpad bytes
 * the result is 0 when the data is undamaged. */
uint8_t ds18b20_crc8(const uint8_t *data, size_t len);

/* Scratchpad -> temperature in hundredths of a degree (2506 = 25.06 °C).
 * Returns 0 on success, -1 if the CRC is wrong or the value is outside
 * the sensor's -55..+125 °C range, or is the 85.00 °C power-up value
 * (the sensor never did a conversion). */
int ds18b20_decode(const uint8_t scratchpad[DS18B20_SCRATCHPAD_LEN],
                   int32_t *centi_celsius);

#endif /* DS18B20_MATH_H */
