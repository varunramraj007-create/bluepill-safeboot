/*
 * app_slot_a.ld - an app linked to run from slot A.
 *
 * Code on a Cortex-M3 is not "position independent" by default: a
 * function call or a pointer to a string uses absolute addresses chosen
 * here, at link time. So the SAME source is linked twice, once per slot,
 * and the bootloader refuses to put an A-image into slot B.
 * Must match common/sb_layout.h (SB_SLOT_A_ADDR + 1 KB header page).
 */
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08002C00, LENGTH = 26K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 20K - 16
}

INCLUDE sections.ld
