/*
 * sections.ld - WHAT goes where, shared by all three programs.
 * Each program's own .ld file says WHERE (its MEMORY block), then
 * includes this file. See project 1's linker script for a line-by-line
 * explanation of these sections.
 */
ENTRY(Reset_Handler)

/* Stack starts at the end of RAM. RAM's LENGTH already leaves out the
 * last 16 bytes (the bootloader <-> app mailbox, SB_SHARED_RAM_ADDR). */
_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .isr_vector :
    {
        KEEP(*(.isr_vector))   /* MUST be first: the CPU/bootloader looks here */
        . = ALIGN(4);
    } > FLASH

    .text :
    {
        *(.text) *(.text*)
        . = ALIGN(4);
    } > FLASH

    .rodata :
    {
        *(.rodata) *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data) *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss) *(.bss*) *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    ASSERT(_ebss + 2048 <= _estack, "Not enough RAM left for the stack")
}
