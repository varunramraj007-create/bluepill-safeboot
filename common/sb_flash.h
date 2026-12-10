/*
 * sb_flash.h - the "hardware abstraction layer" (HAL) for flash memory.
 *
 * The bootloader logic (sb_core.c, sb_boot.c, sb_image.c) never touches a
 * register. It only calls these three things. On the Blue Pill they are
 * real flash operations (firmware/src/flash.c). On Ubuntu they act on a
 * 64 KB array that behaves like NOR flash (linux/src/flash_sim.c).
 * That is how the SAME bootloader code is unit-tested on your laptop.
 *
 * NOR flash rules (both versions obey them):
 *   - erased bytes read 0xFF;
 *   - erase works on whole 1 KB pages;
 *   - programming writes 16-bit half-words at even addresses, and only
 *     into half-words that are still erased (0xFFFF).
 */
#ifndef SB_FLASH_H
#define SB_FLASH_H

#include <stdint.h>

#include "sb_layout.h"

typedef struct {
    /* Where flash address SB_FLASH_BASE can be read from. On the Blue
     * Pill: (const uint8_t *)0x08000000. On Linux: the simulated array. */
    const uint8_t *mem;
    /* Erase the page that starts at addr. Returns 0 on success. */
    int (*erase_page)(uint32_t addr);
    /* Program len bytes (len and addr even). Returns 0 on success. */
    int (*program)(uint32_t addr, const uint8_t *data, uint32_t len);
} sb_flash_t;

static inline const uint8_t *sb_flash_at(const sb_flash_t *f, uint32_t addr)
{
    return f->mem + (addr - SB_FLASH_BASE);
}

#endif /* SB_FLASH_H */
