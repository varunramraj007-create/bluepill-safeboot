/*
 * flash.c - erase and program the STM32F103's internal flash
 * (RM0008 section 3.3.3 and the flash programming manual PM0075).
 *
 * Steps:
 *   unlock   write KEY1 then KEY2 to FLASH_KEYR (protects against a stray
 *            write wiping your program)
 *   erase    set PER, put the page address in AR, set STRT, wait for BSY=0
 *   program  set PG, then write 16-bit values to the flash address like
 *            normal memory, wait for BSY=0 after each one
 *   lock     set LOCK again
 *
 * While the flash is busy the CPU simply stalls on its next instruction
 * fetch (we run from the same flash), then carries on. ~20 ms per page
 * erase, ~50 us per half-word.
 *
 * SAFETY: this driver refuses to touch the bootloader's own 8 KB. A bug
 * in an app (or a bad request) can never brick the board.
 */
#include "flash.h"

#include "stm32f103.h"

#define FLASH_TIMEOUT 2000000u

static int erase_page(uint32_t addr);
static int program(uint32_t addr, const uint8_t *data, uint32_t len);

const sb_flash_t g_flash = {(const uint8_t *)SB_FLASH_BASE, erase_page, program};

static int allowed(uint32_t addr, uint32_t len)
{
    const uint32_t lo = SB_STATE_ADDR; /* everything after the bootloader */
    const uint32_t hi = SB_FLASH_BASE + SB_FLASH_SIZE;
    return addr >= lo && len <= hi - lo && addr - lo <= (hi - lo) - len;
}

static void unlock(void)
{
    if (FLASH_CR & FLASH_CR_LOCK) {
        FLASH_KEYR = FLASH_KEY1;
        FLASH_KEYR = FLASH_KEY2;
    }
}

static void lock(void)
{
    FLASH_CR |= FLASH_CR_LOCK;
}

/* Wait for the operation to end; returns -1 on a programming error. */
static int wait_done(void)
{
    for (uint32_t i = 0; i < FLASH_TIMEOUT && (FLASH_SR & FLASH_SR_BSY); i++) {
    }
    uint32_t sr = FLASH_SR;
    FLASH_SR = sr & (FLASH_SR_PGERR | FLASH_SR_WRPRTERR | FLASH_SR_EOP); /* clear */
    if (sr & FLASH_SR_BSY) {
        return -1;
    }
    return (sr & (FLASH_SR_PGERR | FLASH_SR_WRPRTERR)) ? -1 : 0;
}

static int erase_page(uint32_t addr)
{
    if (!allowed(addr, SB_PAGE_SIZE) || (addr % SB_PAGE_SIZE) != 0u) {
        return -1;
    }
    unlock();
    wait_done();
    FLASH_CR |= FLASH_CR_PER;
    FLASH_AR = addr;
    FLASH_CR |= FLASH_CR_STRT;
    int rc = wait_done();
    FLASH_CR &= ~FLASH_CR_PER;
    lock();

    /* Trust, but verify: every byte must read 0xFF now. */
    const volatile uint32_t *p = (const volatile uint32_t *)addr;
    for (uint32_t i = 0; rc == 0 && i < SB_PAGE_SIZE / 4u; i++) {
        if (p[i] != 0xFFFFFFFFu) {
            rc = -1;
        }
    }
    return rc;
}

static int program(uint32_t addr, const uint8_t *data, uint32_t len)
{
    if (!allowed(addr, len) || (addr & 1u) || (len & 1u)) {
        return -1;
    }
    int rc = 0;
    unlock();
    wait_done();
    FLASH_CR |= FLASH_CR_PG;
    for (uint32_t i = 0; i < len; i += 2u) {
        /* Build the half-word from bytes: data may be unaligned. */
        uint16_t hw = (uint16_t)(data[i] | ((uint16_t)data[i + 1] << 8));
        volatile uint16_t *dst = (volatile uint16_t *)(addr + i);
        *dst = hw;
        if (wait_done() != 0 || *dst != hw) {
            rc = -1;
            break;
        }
    }
    FLASH_CR &= ~FLASH_CR_PG;
    lock();
    return rc;
}
