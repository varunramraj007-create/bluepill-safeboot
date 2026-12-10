/*
 * startup.c - the first code that runs, for the bootloader AND the apps.
 *
 * The same file works for all of them because the linker script decides
 * WHERE the vector table goes: 0x08000000 for the bootloader, 0x08002C00
 * for an app in slot A, 0x08009800 for slot B.
 *
 * New compared to project 1: Reset_Handler writes its own vector table
 * address into SCB->VTOR. The CPU always starts with the table at
 * 0x08000000 (the bootloader's). An app must point the CPU at ITS table,
 * or its interrupts (SysTick!) would run the bootloader's handlers.
 * The bootloader does this before jumping too; doing it here as well
 * means an app also works when started directly by a debugger.
 */
#include <stdint.h>

#include "stm32f103.h"

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;

int main(void);

void Reset_Handler(void);
void Default_Handler(void);

void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

typedef void (*vector_t)(void);

#define CORE_VECTORS 16
#define STM32F103_IRQS 60 /* the full table: 76 entries = 304 bytes */

__attribute__((section(".isr_vector"), used))
const vector_t vector_table[CORE_VECTORS + STM32F103_IRQS] = {
    (vector_t)&_estack,
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    MemManage_Handler,
    BusFault_Handler,
    UsageFault_Handler,
    0, 0, 0, 0,
    SVC_Handler,
    DebugMon_Handler,
    0,
    PendSV_Handler,
    SysTick_Handler,
    [CORE_VECTORS ... CORE_VECTORS + STM32F103_IRQS - 1] = Default_Handler,
};

void Reset_Handler(void)
{
    SCB_VTOR = (uint32_t)vector_table;

    uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata;) {
        *dst++ = *src++;
    }
    for (uint32_t *dst = &_sbss; dst < &_ebss;) {
        *dst++ = 0;
    }
    __asm volatile("cpsie i"); /* interrupts on, whatever ran before us */

    main();
    for (;;) {
    }
}

/* A crash (HardFault) or unexpected interrupt ends here and stays here.
 * In an app, the watchdog then resets the chip: that is how a crashing
 * new image gets rolled back. */
void Default_Handler(void)
{
    for (;;) {
    }
}
