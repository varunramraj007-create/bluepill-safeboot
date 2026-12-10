/*
 * system.c - see system.h.
 */
#include "system.h"

#include "sb_layout.h"
#include "stm32f103.h"

#define LSI_HZ 40000u
#define IWDG_PRESCALER_64 4u /* 40 kHz / 64 = 625 ticks per second */
#define IWDG_MAX_RELOAD 0xFFFu
#define IWDG_SYNC_TIMEOUT 100000u

void watchdog_start(uint32_t ms)
{
    uint32_t reload = ms * (LSI_HZ / 64u) / 1000u;
    if (reload > IWDG_MAX_RELOAD) {
        reload = IWDG_MAX_RELOAD;
    }
    IWDG_KR = IWDG_KEY_START;  /* starts LSI and the counter */
    IWDG_KR = IWDG_KEY_ACCESS; /* unlock PR and RLR */
    IWDG_PR = IWDG_PRESCALER_64;
    IWDG_RLR = reload;
    for (uint32_t i = 0; i < IWDG_SYNC_TIMEOUT && (IWDG_SR & 3u); i++) {
    }
    IWDG_KR = IWDG_KEY_RELOAD;
}

void watchdog_kick(void)
{
    IWDG_KR = IWDG_KEY_RELOAD;
}

void system_reset(void)
{
    __asm volatile("dsb" ::: "memory");
    SCB_AIRCR = SCB_AIRCR_SYSRESET;
    __asm volatile("dsb" ::: "memory");
    for (;;) {
    }
}

const char *system_reset_reason(void)
{
    uint32_t csr = RCC_CSR;
    RCC_CSR |= RCC_CSR_RMVF;
    /* Several flags can be set (power-on also sets the pin flag), so
     * check the most specific first. */
    if (csr & RCC_CSR_IWDGRSTF) {
        return "WATCHDOG";
    }
    if (csr & RCC_CSR_SFTRSTF) {
        return "software";
    }
    if (csr & RCC_CSR_PORRSTF) {
        return "power-on";
    }
    if (csr & RCC_CSR_PINRSTF) {
        return "RESET button";
    }
    return "unknown";
}

void system_jump(uint32_t vt_addr)
{
    const volatile uint32_t *vt = (const volatile uint32_t *)vt_addr;
    uint32_t sp = vt[0]; /* entry 0: the app's initial stack pointer */
    uint32_t pc = vt[1]; /* entry 1: the app's Reset_Handler (Thumb bit set) */

    SCB_VTOR = vt_addr;
    /* Load the app's stack pointer and branch to its Reset_Handler.
     * After "bx" the bootloader is gone; nothing of it runs again until
     * the next reset. */
    __asm volatile("msr msp, %0\n\t"
                   "bx %1\n\t" ::"r"(sp), "r"(pc) : "memory");
    for (;;) {
    }
}
