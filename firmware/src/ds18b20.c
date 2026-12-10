/*
 * ds18b20.c - 1-Wire "bit-banging": one pin, open-drain, with the 4.7 kΩ
 * pull-up making the line high when nobody pulls it low. Every bit is a
 * time slot a few microseconds long (timings from the DS18B20 datasheet).
 *
 * Interrupts are switched off during each slot, so that a SysTick
 * interrupt in the middle can't stretch a 6 us pulse into a 20 us one.
 * The slots are short (< 70 us), so nothing else suffers.
 */
#include "ds18b20.h"

#include "clock.h"
#include "ds18b20_math.h"
#include "gpio.h"
#include "stm32f103.h"

#define GPIO_CFG_OUTPUT_OD 0x6u /* open-drain, 2 MHz */

#define CMD_SKIP_ROM 0xCCu     /* only one sensor on the bus: talk to "all" */
#define CMD_CONVERT 0x44u
#define CMD_READ_SCRATCH 0xBEu

static void line_low(void)
{
    gpio_write(DS18B20_PORT, DS18B20_PIN, 0);
}

static void line_release(void)
{
    gpio_write(DS18B20_PORT, DS18B20_PIN, 1); /* open-drain: let go */
}

static int line_read(void)
{
    return (GPIO_IDR(DS18B20_PORT) >> DS18B20_PIN) & 1u;
}

void ds18b20_init(void)
{
    gpio_config(DS18B20_PORT, DS18B20_PIN, GPIO_CFG_OUTPUT_OD);
    line_release();
}

/* Reset pulse; returns 1 if a sensor answered with a presence pulse. */
static int bus_reset(void)
{
    line_low();
    clock_delay_us(480);
    __asm volatile("cpsid i");
    line_release();
    clock_delay_us(70);
    int present = !line_read(); /* sensor holds the line LOW */
    __asm volatile("cpsie i");
    clock_delay_us(410);
    return present;
}

static void write_bit(int bit)
{
    __asm volatile("cpsid i");
    line_low();
    clock_delay_us(bit ? 6 : 60);
    line_release();
    __asm volatile("cpsie i");
    clock_delay_us(bit ? 64 : 10);
}

static int read_bit(void)
{
    __asm volatile("cpsid i");
    line_low();
    clock_delay_us(6);
    line_release();
    clock_delay_us(7); /* sample before 15 us from the falling edge */
    int bit = line_read();
    __asm volatile("cpsie i");
    clock_delay_us(57);
    return bit;
}

static void write_byte(uint8_t b)
{
    for (int i = 0; i < 8; i++) { /* least significant bit first */
        write_bit(b & 1u);
        b >>= 1;
    }
}

static uint8_t read_byte(void)
{
    uint8_t b = 0;
    for (int i = 0; i < 8; i++) {
        b = (uint8_t)(b | (read_bit() << i));
    }
    return b;
}

int ds18b20_start(void)
{
    if (!bus_reset()) {
        return -1;
    }
    write_byte(CMD_SKIP_ROM);
    write_byte(CMD_CONVERT);
    return 0;
}

int ds18b20_read(int32_t *centi_celsius)
{
    if (!bus_reset()) {
        return -1;
    }
    write_byte(CMD_SKIP_ROM);
    write_byte(CMD_READ_SCRATCH);
    uint8_t pad[DS18B20_SCRATCHPAD_LEN];
    for (int i = 0; i < DS18B20_SCRATCHPAD_LEN; i++) {
        pad[i] = read_byte();
    }
    return ds18b20_decode(pad, centi_celsius);
}
