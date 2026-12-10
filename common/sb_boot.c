/*
 * sb_boot.c - boot state log (in flash) and the boot policy.
 */
#include "sb_boot.h"

#include <stddef.h>

#include "sb_crc.h"

/* One record as stored in flash. 16 bytes = 8 half-words. */
typedef struct {
    uint32_t magic;
    uint32_t seq;
    uint8_t active;
    uint8_t pending;
    uint8_t attempts;
    uint8_t failed;
    uint32_t crc; /* CRC32 of the 12 bytes above */
} sb_record_t;

_Static_assert(sizeof(sb_record_t) == 16, "record must be 16 bytes");

#define RECORD_SIZE ((uint32_t)sizeof(sb_record_t))
#define RECORDS_PER_PAGE (SB_PAGE_SIZE / RECORD_SIZE) /* 64 */

static uint32_t page_addr(uint32_t page)
{
    return SB_STATE_ADDR + page * SB_PAGE_SIZE;
}

static uint32_t record_addr(uint32_t page, uint32_t index)
{
    return page_addr(page) + index * RECORD_SIZE;
}

static void read_record(const sb_flash_t *f, uint32_t addr, sb_record_t *r)
{
    const uint8_t *src = sb_flash_at(f, addr);
    for (uint32_t i = 0; i < RECORD_SIZE; i++) {
        ((uint8_t *)r)[i] = src[i];
    }
}

static int record_is_valid(const sb_record_t *r)
{
    return r->magic == SB_STATE_MAGIC &&
           r->crc == sb_crc32_update(0, (const uint8_t *)r,
                                     offsetof(sb_record_t, crc));
}

static int record_is_erased(const sb_flash_t *f, uint32_t addr)
{
    const uint8_t *p = sb_flash_at(f, addr);
    for (uint32_t i = 0; i < RECORD_SIZE; i++) {
        if (p[i] != 0xFFu) {
            return 0;
        }
    }
    return 1;
}

sb_state_t sb_state_fresh(void)
{
    sb_state_t s = {SB_SLOT_NONE, SB_SLOT_NONE, 0, SB_SLOT_NONE, 0};
    return s;
}

/* Finds the newest valid record. Returns 1 and its page if found. */
static int find_newest(const sb_flash_t *f, sb_record_t *best,
                       uint32_t *best_page)
{
    int found = 0;
    for (uint32_t page = 0; page < SB_STATE_PAGES; page++) {
        for (uint32_t i = 0; i < RECORDS_PER_PAGE; i++) {
            sb_record_t r;
            read_record(f, record_addr(page, i), &r);
            if (record_is_valid(&r) && (!found || r.seq > best->seq)) {
                *best = r;
                *best_page = page;
                found = 1;
            }
        }
    }
    return found;
}

int sb_state_load(const sb_flash_t *f, sb_state_t *out)
{
    sb_record_t r;
    uint32_t page;
    if (!find_newest(f, &r, &page)) {
        return 0;
    }
    out->active = r.active;
    out->pending = r.pending;
    out->attempts = r.attempts;
    out->failed = r.failed;
    out->seq = r.seq;
    return 1;
}

/* First erased record slot in a page, or -1 if the page is full. */
static int first_free(const sb_flash_t *f, uint32_t page)
{
    for (uint32_t i = 0; i < RECORDS_PER_PAGE; i++) {
        if (record_is_erased(f, record_addr(page, i))) {
            return (int)i;
        }
    }
    return -1;
}

int sb_state_save(const sb_flash_t *f, sb_state_t *st)
{
    sb_record_t newest;
    uint32_t page = 0;
    int have = find_newest(f, &newest, &page);

    int index = first_free(f, page);
    if (index < 0) {
        /* Page full: move to the other page. It only holds OLDER
         * records, so erasing it can never lose the newest one. */
        page = (page + 1u) % SB_STATE_PAGES;
        if (f->erase_page(page_addr(page)) != 0) {
            return -1;
        }
        index = 0;
    }

    sb_record_t r;
    r.magic = SB_STATE_MAGIC;
    r.seq = have ? newest.seq + 1u : 1u;
    r.active = st->active;
    r.pending = st->pending;
    r.attempts = st->attempts;
    r.failed = st->failed;
    r.crc = sb_crc32_update(0, (const uint8_t *)&r, offsetof(sb_record_t, crc));

    uint32_t addr = record_addr(page, (uint32_t)index);
    if (f->program(addr, (const uint8_t *)&r, RECORD_SIZE) != 0) {
        return -1;
    }
    sb_record_t check;
    read_record(f, addr, &check);
    if (!record_is_valid(&check) || check.seq != r.seq) {
        return -1;
    }
    st->seq = r.seq;
    return 0;
}

/* ------------------------------------------------------------------ */

static int is_slot(uint8_t s)
{
    return s < SB_SLOT_COUNT;
}

static int same_state(const sb_state_t *a, const sb_state_t *b)
{
    return a->active == b->active && a->pending == b->pending &&
           a->attempts == b->attempts && a->failed == b->failed;
}

/* Newest valid slot that did not fail its trial, or -1. */
static int pick_best(const int valid[], const uint32_t version[], uint8_t failed)
{
    int best = -1;
    for (int i = 0; i < SB_SLOT_COUNT; i++) {
        if (!valid[i] || i == (int)failed) {
            continue;
        }
        if (best < 0 || version[i] > version[best]) {
            best = i;
        }
    }
    return best;
}

void sb_decide(const sb_state_t *state, const int valid[SB_SLOT_COUNT],
               const uint32_t version[SB_SLOT_COUNT], sb_decision_t *out)
{
    const sb_state_t orig = state ? *state : sb_state_fresh();
    sb_state_t s = orig;
    int rolled_back = 0;

    /* 1. Forget anything that points at a missing or damaged image. */
    if (!is_slot(s.active) || !valid[s.active]) {
        s.active = SB_SLOT_NONE;
    }
    if (!is_slot(s.pending) || !valid[s.pending] || s.pending == s.active) {
        s.pending = SB_SLOT_NONE;
        s.attempts = 0;
    }
    if (!is_slot(s.failed)) {
        s.failed = SB_SLOT_NONE;
    }

    out->trial = 0;

    /* 2. A new image is waiting: give it a trial boot, or give up on it. */
    if (s.pending != SB_SLOT_NONE) {
        if (s.attempts < SB_MAX_TRIAL_BOOTS) {
            s.attempts++;
            out->slot = s.pending;
            out->trial = 1;
            out->reason = "trial boot of the new image";
            goto done;
        }
        s.failed = s.pending;
        s.pending = SB_SLOT_NONE;
        s.attempts = 0;
        rolled_back = 1;
    }

    /* 3. Normal case: boot the confirmed image. */
    if (s.active != SB_SLOT_NONE) {
        out->slot = s.active;
        out->reason = rolled_back ? "new image never confirmed: ROLLED BACK"
                                  : "booting the confirmed image";
        goto done;
    }

    /* 4. No record (new board, or state lost): pick the newest image. */
    out->slot = pick_best(valid, version, s.failed);
    if (out->slot >= 0) {
        s.active = (uint8_t)out->slot;
        out->reason = rolled_back ? "new image never confirmed: ROLLED BACK"
                                  : "no confirmed image: chose the newest valid one";
    } else {
        out->reason = rolled_back ? "the only image failed its trial: waiting for an update"
                                  : "no valid image: waiting for an update";
    }

done:
    out->rolled_back = rolled_back;
    out->new_state = s;
    out->new_state.seq = orig.seq;
    out->state_changed = !same_state(&orig, &s);
}

int sb_confirm(const sb_flash_t *f, int my_slot)
{
    sb_state_t s;
    int have = sb_state_load(f, &s);

    if (have && s.active == my_slot && s.pending != my_slot &&
        s.failed != my_slot) {
        return 0; /* already the confirmed image: no flash write needed */
    }
    if (!have) {
        s = sb_state_fresh();
    }
    s.active = (uint8_t)my_slot;
    if (s.pending == my_slot) {
        s.pending = SB_SLOT_NONE;
        s.attempts = 0;
    }
    if (s.failed == my_slot) {
        s.failed = SB_SLOT_NONE;
    }
    return (sb_state_save(f, &s) == 0) ? 1 : -1;
}
