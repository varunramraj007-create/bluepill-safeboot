/*
 * system.h - watchdog, reset, reset reason, and the jump into an app.
 */
#ifndef SYSTEM_H
#define SYSTEM_H

#include <stdint.h>

#include "sb_layout.h"

/* The independent watchdog runs from its own ~40 kHz oscillator (LSI).
 * Once started it can NOT be stopped: only a reset stops it. If nobody
 * calls watchdog_kick() within ~ms milliseconds, it resets the chip.
 * (LSI is only accurate to 30-60 kHz, so 2000 ms means 1.3 to 2.7 s.) */
void watchdog_start(uint32_t ms);
void watchdog_kick(void);

void system_reset(void) __attribute__((noreturn));

/* Why did we start? Returns a short word and clears the flags. */
const char *system_reset_reason(void);

/* The 16 bytes at the top of RAM that survive a reset (see sb_layout.h). */
#define SHARED_MAGIC (*(volatile uint32_t *)SB_SHARED_RAM_ADDR)

/* Hand the CPU over to the program whose vector table is at vt_addr.
 * Never returns. */
void system_jump(uint32_t vt_addr) __attribute__((noreturn));

#endif /* SYSTEM_H */
