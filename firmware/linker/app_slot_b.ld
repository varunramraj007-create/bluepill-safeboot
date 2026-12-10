/*
 * app_slot_b.ld - an app linked to run from slot B. See app_slot_a.ld.
 * Must match common/sb_layout.h (SB_SLOT_B_ADDR + 1 KB header page).
 */
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08009800, LENGTH = 26K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 20K - 16
}

INCLUDE sections.ld
