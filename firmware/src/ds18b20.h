/*
 * ds18b20.h - DS18B20 digital temperature sensor on a 1-Wire bus.
 *
 * Wiring (TO-92 package, flat side facing you, legs down: GND, DQ, VDD):
 *   GND -> GND,  VDD -> 3.3V,  DQ -> PA1,  4.7 kΩ resistor between DQ and 3.3V
 *
 * Cheap, digital (no ADC noise), and it can say "I'm here" (presence
 * pulse) and "this data is intact" (CRC8). That makes it a great
 * SELF-TEST for a SafeBoot app: no sensor or bad data = not healthy = the
 * new firmware never confirms = automatic rollback.
 */
#ifndef DS18B20_H
#define DS18B20_H

#include <stdint.h>

#define DS18B20_PORT GPIOA_BASE
#define DS18B20_PIN 1u
#define DS18B20_CONVERSION_MS 750u /* 12-bit conversion time */

void ds18b20_init(void);
/* Start a conversion. Returns 0, or -1 if no sensor answered. */
int ds18b20_start(void);
/* At least 750 ms after start: read it. 0 = ok, -1 = no sensor / bad CRC. */
int ds18b20_read(int32_t *centi_celsius);

#endif /* DS18B20_H */
