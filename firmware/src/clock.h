/*
 * clock.h - CPU clock and the 1 ms SysTick counter.
 *
 * The bootloader stays on the internal 8 MHz oscillator (HSI): nothing to
 * go wrong, and flash programming needs HSI running anyway. The apps
 * switch to 72 MHz from the crystal, like project 1.
 */
#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>

void clock_init_hsi_8mhz(void);
void clock_init_72mhz(void);  /* falls back to 8 MHz if the crystal fails */
void clock_stop_systick(void);

uint32_t clock_millis(void);
void clock_delay_ms(uint32_t ms);
void clock_delay_us(uint16_t us); /* apps only: needs clock_init_72mhz() */
uint32_t clock_pclk2_hz(void);  /* clock of USART1 and ADC1 */
int clock_on_crystal(void);

#endif /* CLOCK_H */
