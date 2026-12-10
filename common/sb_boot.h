/*
 * sb_boot.h - the boot state log and the boot decision.
 *
 * BOOT STATE = which slot is "active" (confirmed good), which one is
 * "pending" (new, on trial), how many trial boots it has had, and which
 * slot last FAILED a trial. It lives in two flash pages as a log of
 * 16-byte records; the record with the highest sequence number wins.
 *
 * Why a log instead of overwriting one value? Flash must be erased (a
 * whole page, ~20 ms) before it can be rewritten. If power is cut during
 * that erase, the value is gone. With a log we only ever ADD a record into
 * erased space; we erase a page only after the newest record is safely in
 * the OTHER page. Power can fail at any instant and one good record is
 * always left. A half-written record fails its CRC and is ignored.
 */
#ifndef SB_BOOT_H
#define SB_BOOT_H

#include <stdint.h>

#include "sb_flash.h"

#define SB_STATE_MAGIC 0x54534253u /* bytes "SBST" */

typedef struct {
    uint8_t active;   /* 0 = A, 1 = B, SB_SLOT_NONE */
    uint8_t pending;  /* slot on trial, or SB_SLOT_NONE */
    uint8_t attempts; /* trial boots so far */
    uint8_t failed;   /* slot that failed its trial, or SB_SLOT_NONE */
    uint32_t seq;     /* record number, filled in by sb_state_save */
} sb_state_t;

/* What a brand-new board starts with: nothing active, nothing pending. */
sb_state_t sb_state_fresh(void);

/* Newest valid record -> *out. Returns 1 if found, 0 if the log is empty
 * or every record is damaged. */
int sb_state_load(const sb_flash_t *f, sb_state_t *out);

/* Append a record (sets st->seq). Returns 0 on success. */
int sb_state_save(const sb_flash_t *f, sb_state_t *st);

typedef struct {
    int slot;          /* 0 or 1 = boot that slot, -1 = stay in bootloader */
    int trial;         /* 1 if it is a trial boot of a new image */
    int rolled_back;   /* 1 if a new image just failed its last trial */
    int state_changed; /* 1 if new_state must be saved BEFORE booting */
    sb_state_t new_state;
    const char *reason; /* one line for the log */
} sb_decision_t;

/* The whole boot policy, as a pure function: no flash, no hardware.
 *   state   = loaded state, or NULL if there is none
 *   valid   = valid[s] is 1 if slot s holds a complete, undamaged image
 *   version = version of each slot (only read when valid) */
void sb_decide(const sb_state_t *state, const int valid[SB_SLOT_COUNT],
               const uint32_t version[SB_SLOT_COUNT], sb_decision_t *out);

/* Called by an app once it knows it works. Makes my_slot the active slot.
 * Returns 1 if it wrote a record, 0 if nothing needed changing, -1 on a
 * flash error. */
int sb_confirm(const sb_flash_t *f, int my_slot);

#endif /* SB_BOOT_H */
