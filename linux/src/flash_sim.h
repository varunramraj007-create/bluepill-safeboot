/*
 * flash_sim.h - a pretend 64 KB STM32 flash, for tests and the fake
 * bootloader. It enforces the same rules as the real chip, so a bug that
 * would break real flash (writing without erasing, odd addresses...)
 * also fails here.
 */
#ifndef FLASH_SIM_H
#define FLASH_SIM_H

#include <stdint.h>

#include "sb_flash.h"

/* Start with every byte erased (0xFF). Returns the HAL to pass around. */
const sb_flash_t *flash_sim_init(void);

/* Optional: keep the flash in a file, so it survives restarts of the fake
 * bootloader ("power cycles"). Loads the file if it exists. 0 = ok. */
int flash_sim_attach_file(const char *path);

/* Raw access for tests (e.g. to damage a byte on purpose). */
uint8_t *flash_sim_bytes(void);

/* Make the Nth program/erase call from now fail as if power was cut in
 * the middle of it (half the bytes written). 0 = never. For tests. */
void flash_sim_fail_after(int operations);

/* Counters, so tests can check how much flash wear something causes. */
unsigned flash_sim_erase_count(void);

#endif /* FLASH_SIM_H */
