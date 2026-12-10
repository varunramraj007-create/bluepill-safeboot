/*
 * bootloader.ld - the bootloader lives in the first 8 KB, where the CPU
 * starts after every reset. If it grows past 8 KB, the link FAILS (better
 * than silently overlapping the boot state pages).
 * Must match common/sb_layout.h.
 */
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 8K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 20K - 16
}

INCLUDE sections.ld
