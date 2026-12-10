/*
 * flash_sim.c - NOR flash simulator (see flash_sim.h).
 */
#include "flash_sim.h"

#include <stdio.h>
#include <string.h>

static uint8_t g_mem[SB_FLASH_SIZE];
static const char *g_path;
static int g_fail_countdown;
static unsigned g_erases;

static int sim_erase(uint32_t addr);
static int sim_program(uint32_t addr, const uint8_t *data, uint32_t len);

static const sb_flash_t g_flash = {g_mem, sim_erase, sim_program};

static void save_file(void)
{
    if (g_path == NULL) {
        return;
    }
    FILE *f = fopen(g_path, "wb");
    if (f != NULL) {
        fwrite(g_mem, 1, sizeof(g_mem), f);
        fclose(f);
    }
}

/* Returns 1 if this operation should "lose power" half way. */
static int power_cut_now(void)
{
    if (g_fail_countdown > 0 && --g_fail_countdown == 0) {
        return 1;
    }
    return 0;
}

static int in_flash(uint32_t addr, uint32_t len)
{
    return addr >= SB_FLASH_BASE && len <= SB_FLASH_SIZE &&
           addr - SB_FLASH_BASE <= SB_FLASH_SIZE - len;
}

static int sim_erase(uint32_t addr)
{
    if (!in_flash(addr, SB_PAGE_SIZE) || (addr % SB_PAGE_SIZE) != 0u) {
        return -1;
    }
    uint8_t *page = &g_mem[addr - SB_FLASH_BASE];
    g_erases++;
    if (power_cut_now()) {
        memset(page, 0xFF, SB_PAGE_SIZE / 2u); /* erase stopped half way */
        save_file();
        return -1;
    }
    memset(page, 0xFF, SB_PAGE_SIZE);
    save_file();
    return 0;
}

static int sim_program(uint32_t addr, const uint8_t *data, uint32_t len)
{
    if (!in_flash(addr, len) || (addr & 1u) || (len & 1u)) {
        return -1;
    }
    uint8_t *dst = &g_mem[addr - SB_FLASH_BASE];
    uint32_t limit = power_cut_now() ? (len / 2u) & ~1u : len;

    for (uint32_t i = 0; i < limit; i += 2) {
        /* Like the STM32 (PGERR): a half-word must be erased first. */
        if (dst[i] != 0xFFu || dst[i + 1] != 0xFFu) {
            save_file();
            return -1;
        }
        dst[i] = data[i];
        dst[i + 1] = data[i + 1];
    }
    save_file();
    return (limit == len) ? 0 : -1;
}

const sb_flash_t *flash_sim_init(void)
{
    memset(g_mem, 0xFF, sizeof(g_mem));
    g_path = NULL;
    g_fail_countdown = 0;
    g_erases = 0;
    return &g_flash;
}

int flash_sim_attach_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    g_path = path;
    if (f == NULL) {
        save_file(); /* first run: create it, all erased */
        return 0;
    }
    size_t got = fread(g_mem, 1, sizeof(g_mem), f);
    fclose(f);
    return (got == sizeof(g_mem)) ? 0 : -1;
}

uint8_t *flash_sim_bytes(void)
{
    return g_mem;
}

void flash_sim_fail_after(int operations)
{
    g_fail_countdown = operations;
}

unsigned flash_sim_erase_count(void)
{
    return g_erases;
}
