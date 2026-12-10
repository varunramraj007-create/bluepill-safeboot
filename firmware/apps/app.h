/*
 * app.h - what every SafeBoot app must do, in one place:
 *
 *   1. kick the watchdog often (the bootloader started it)
 *   2. confirm itself once it has been healthy for SB_CONFIRM_AFTER_MS
 *   3. reboot into the bootloader when sbflash sends the line "bootloader"
 *
 * An app's main() looks like:
 *     app_init();
 *     for (;;) { ...do its job...; app_poll(job_is_healthy); }
 *
 * APP_NAME and APP_VERSION come from the Makefile (-D...), the same
 * values sbimage writes into the image header.
 */
#ifndef APP_H
#define APP_H

#include <stdint.h>

void app_init(void);
void app_poll(int healthy);
int app_slot(void);   /* 0 = A, 1 = B: where this copy was linked to run */

#endif /* APP_H */
