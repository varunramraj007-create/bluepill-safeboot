/*
 * sb_layout.h - the flash memory map. ONE file, used by the bootloader,
 * the apps and the Linux tools.
 *
 * STM32F103C8: 64 KB of flash, split into 64 pages of 1 KB. A page is the
 * smallest piece you can erase.
 *
 *   0x08000000 +-------------------------+
 *              | bootloader      8 KB    |  pages 0-7, flashed ONCE
 *   0x08002000 +-------------------------+
 *              | boot state log  2 KB    |  pages 8-9 (two pages, ping-pong)
 *   0x08002800 +-------------------------+
 *              | slot A header   1 KB    |  written LAST = "commit"
 *   0x08002C00 |.........................|
 *              | slot A app     26 KB    |  vector table + code
 *   0x08009400 +-------------------------+
 *              | slot B header   1 KB    |
 *   0x08009800 |.........................|
 *              | slot B app     26 KB    |
 *   0x08010000 +-------------------------+  end of the 64 KB
 *
 * If you change a number here, change the linker scripts in
 * firmware/linker/ to match (the linker cannot read C headers).
 */
#ifndef SB_LAYOUT_H
#define SB_LAYOUT_H

#define SB_FLASH_BASE 0x08000000u
#define SB_FLASH_SIZE (64u * 1024u)
#define SB_PAGE_SIZE 1024u

#define SB_BOOTLOADER_ADDR 0x08000000u
#define SB_BOOTLOADER_SIZE (8u * 1024u)

#define SB_STATE_ADDR 0x08002000u
#define SB_STATE_PAGES 2u

#define SB_SLOT_COUNT 2
#define SB_SLOT_A_ADDR 0x08002800u
#define SB_SLOT_B_ADDR 0x08009400u
#define SB_SLOT_SIZE (27u * 1024u)
#define SB_HEADER_AREA SB_PAGE_SIZE /* header owns the slot's first page */
#define SB_APP_OFFSET SB_HEADER_AREA
#define SB_APP_MAX_SIZE (SB_SLOT_SIZE - SB_HEADER_AREA) /* 26 KB */

#define SB_SLOT_NONE 0xFFu

/* RAM: 20 KB at 0x20000000. The last 16 bytes are NOT used by the C
 * runtime of either program (both linker scripts end RAM before them), so
 * a value written there by the app survives a reset into the bootloader. */
#define SB_RAM_BASE 0x20000000u
#define SB_RAM_SIZE (20u * 1024u)
#define SB_SHARED_RAM_ADDR (SB_RAM_BASE + SB_RAM_SIZE - 16u) /* 0x20004FF0 */
#define SB_ENTER_UPDATE_MAGIC 0xB007105Du /* "boot: stay in update mode" */

/* Boot policy */
#define SB_MAX_TRIAL_BOOTS 3u     /* new image gets 3 chances to confirm */
#define SB_KNOCK_WINDOW_MS 500u   /* bootloader listens this long at reset */
#define SB_WATCHDOG_MS 2000u      /* app must kick the watchdog this often */
#define SB_CONFIRM_AFTER_MS 5000u /* app confirms after 5 s of good health */

#endif /* SB_LAYOUT_H */
