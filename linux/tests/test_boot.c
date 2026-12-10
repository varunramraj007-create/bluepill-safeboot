/*
 * test_boot.c - the boot policy (sb_decide), the boot state log in flash,
 * power cuts, and the app's confirm. This is the heart of "safe update".
 */
#include <string.h>

#include "flash_sim.h"
#include "sb_boot.h"
#include "sim_helpers.h"
#include "test_util.h"

#define NONE SB_SLOT_NONE
#define V1 SB_VERSION(1, 0, 0)
#define V2 SB_VERSION(2, 0, 0)

static sb_state_t state(uint8_t active, uint8_t pending, uint8_t attempts, uint8_t failed)
{
    sb_state_t s = {active, pending, attempts, failed, 7};
    return s;
}

static void test_decide_normal(void)
{
    const int both[2] = {1, 1};
    const uint32_t ver[2] = {V1, V2};
    sb_decision_t d;

    TEST("confirmed image boots, nothing written to flash");
    sb_state_t s = state(0, NONE, 0, NONE);
    sb_decide(&s, both, ver, &d);
    CHECK_EQ(d.slot, 0);
    CHECK_EQ(d.trial, 0);
    CHECK_EQ(d.state_changed, 0);

    TEST("no record: newest valid image is chosen and made active");
    sb_decide(NULL, both, ver, &d);
    CHECK_EQ(d.slot, 1);
    CHECK_EQ(d.new_state.active, 1);
    CHECK_EQ(d.state_changed, 1);

    TEST("nothing valid: stay in the bootloader");
    const int none[2] = {0, 0};
    sb_decide(NULL, none, ver, &d);
    CHECK_EQ(d.slot, -1);
}

static void test_decide_trial_and_rollback(void)
{
    const int both[2] = {1, 1};
    const uint32_t ver[2] = {V1, V2};
    sb_decision_t d;

    TEST("pending image gets exactly 3 trial boots, then ROLLBACK");
    sb_state_t s = state(0, 1, 0, NONE);
    for (unsigned i = 1; i <= SB_MAX_TRIAL_BOOTS; i++) {
        sb_decide(&s, both, ver, &d);
        CHECK_EQ(d.slot, 1);
        CHECK_EQ(d.trial, 1);
        CHECK_EQ(d.state_changed, 1); /* counter saved BEFORE booting */
        CHECK_EQ(d.new_state.attempts, i);
        s = d.new_state;
    }
    sb_decide(&s, both, ver, &d);
    CHECK_EQ(d.slot, 0);
    CHECK_EQ(d.trial, 0);
    CHECK_EQ(d.new_state.pending, NONE);
    CHECK_EQ(d.new_state.failed, 1);
    CHECK_EQ(d.rolled_back, 1);
    CHECK(strstr(d.reason, "ROLLED BACK") != NULL);

    TEST("after the rollback, the old image keeps booting normally");
    s = d.new_state;
    sb_decide(&s, both, ver, &d);
    CHECK_EQ(d.slot, 0);
    CHECK_EQ(d.state_changed, 0);
    CHECK_EQ(d.rolled_back, 0); /* the "3 beeps" happen only once */

    TEST("first image ever fails its trial: never auto-booted again");
    const int only_b[2] = {0, 1};
    s = state(NONE, 1, SB_MAX_TRIAL_BOOTS, NONE);
    sb_decide(&s, only_b, ver, &d);
    CHECK_EQ(d.slot, -1);
    CHECK_EQ(d.new_state.failed, 1);
    s = d.new_state;
    sb_decide(&s, only_b, ver, &d);
    CHECK_EQ(d.slot, -1); /* "failed" stops the newest-image fallback */

    TEST("rollback with no active image falls back to the other slot");
    s = state(NONE, 1, SB_MAX_TRIAL_BOOTS, NONE);
    sb_decide(&s, both, ver, &d);
    CHECK_EQ(d.slot, 0);
    CHECK_EQ(d.new_state.active, 0);
}

static void test_decide_damaged_images(void)
{
    const uint32_t ver[2] = {V1, V2};
    sb_decision_t d;

    TEST("active image damaged: boot the other valid one");
    const int only_b[2] = {0, 1};
    sb_state_t s = state(0, NONE, 0, NONE);
    sb_decide(&s, only_b, ver, &d);
    CHECK_EQ(d.slot, 1);
    CHECK_EQ(d.new_state.active, 1);

    TEST("pending image damaged: forget it, boot the active one");
    const int only_a[2] = {1, 0};
    s = state(0, 1, 1, NONE);
    sb_decide(&s, only_a, ver, &d);
    CHECK_EQ(d.slot, 0);
    CHECK_EQ(d.new_state.pending, NONE);
    CHECK_EQ(d.new_state.attempts, 0);

    TEST("garbage values in the record are cleaned up");
    const int both[2] = {1, 1};
    s = state(9, 9, 200, 9);
    sb_decide(&s, both, ver, &d);
    CHECK_EQ(d.slot, 1);
    CHECK_EQ(d.new_state.failed, NONE);
}

static void test_state_log(void)
{
    const sb_flash_t *f = flash_sim_init();
    sb_state_t s;

    TEST("empty log: nothing loaded");
    CHECK_EQ(sb_state_load(f, &s), 0);

    TEST("save/load round trip, sequence numbers grow");
    s = state(1, 0, 2, NONE);
    CHECK_EQ(sb_state_save(f, &s), 0);
    CHECK_EQ(s.seq, 1);
    sb_state_t got;
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.active, 1);
    CHECK_EQ(got.pending, 0);
    CHECK_EQ(got.attempts, 2);

    TEST("300 saves wrap across both pages; newest always wins");
    for (unsigned i = 0; i < 300; i++) {
        s = state((uint8_t)(i & 1u), NONE, (uint8_t)i, NONE);
        CHECK_EQ(sb_state_save(f, &s), 0);
    }
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.attempts, (uint8_t)299);
    CHECK_EQ(got.seq, 301);
    /* 64 records per page: an erase only every 64 saves (low wear) */
    CHECK(flash_sim_erase_count() <= 300 / 64 + 1);
}

static void test_power_cuts(void)
{
    TEST("power cut while writing a record: previous record survives");
    const sb_flash_t *f = flash_sim_init();
    sb_state_t s = state(0, NONE, 0, NONE);
    CHECK_EQ(sb_state_save(f, &s), 0);
    s = state(0, 1, 0, NONE);
    flash_sim_fail_after(1);
    CHECK(sb_state_save(f, &s) != 0);
    sb_state_t got;
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.pending, NONE); /* the torn record was ignored */
    CHECK_EQ(sb_state_save(f, &s), 0); /* and the next save works */
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.pending, 1);

    TEST("power cut while erasing the other page: newest record survives");
    f = flash_sim_init();
    for (unsigned i = 0; i < 64; i++) { /* fill page 0 exactly */
        s = state(0, NONE, (uint8_t)i, NONE);
        sb_state_save(f, &s);
    }
    s = state(1, NONE, 99, NONE);
    flash_sim_fail_after(1); /* the erase of page 1 */
    CHECK(sb_state_save(f, &s) != 0);
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.attempts, 63);

    TEST("power cut at EVERY step of an update: old image always boots");
    for (int cut = 1; cut < 60; cut++) {
        f = flash_sim_init();
        CHECK_EQ(install(f, 0, V1, 2000, 1), SB_OK);
        CHECK_EQ(sb_confirm(f, 0), 1);
        flash_sim_fail_after(cut);
        install(f, 1, V2, 3000, 2); /* may die anywhere */
        flash_sim_fail_after(0);

        int valid[2] = {sb_slot_verify(f, 0, NULL), sb_slot_verify(f, 1, NULL)};
        const uint32_t ver[2] = {V1, V2};
        sb_state_t st;
        int have = sb_state_load(f, &st);
        sb_decision_t d;
        sb_decide(have ? &st : NULL, valid, ver, &d);
        CHECK_EQ(valid[0], 1);
        /* either the old image, or the new one on trial if it got fully
         * committed - never a half-written one */
        CHECK(d.slot == 0 || (d.slot == 1 && valid[1] && d.trial));
    }
}

static void test_confirm(void)
{
    const sb_flash_t *f = flash_sim_init();
    sb_state_t got;

    TEST("confirm turns a pending image into the active one");
    CHECK_EQ(install(f, 0, V1, 500, 1), SB_OK);
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.pending, 0);
    CHECK_EQ(sb_confirm(f, 0), 1);
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.active, 0);
    CHECK_EQ(got.pending, NONE);

    TEST("confirming again writes nothing (no flash wear every boot)");
    uint32_t seq = got.seq;
    CHECK_EQ(sb_confirm(f, 0), 0);
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.seq, seq);

    TEST("confirm with an empty log creates a record");
    f = flash_sim_init();
    CHECK_EQ(sb_confirm(f, 1), 1);
    CHECK_EQ(sb_state_load(f, &got), 1);
    CHECK_EQ(got.active, 1);
}

int main(void)
{
    test_decide_normal();
    test_decide_trial_and_rollback();
    test_decide_damaged_images();
    test_state_log();
    test_power_cuts();
    test_confirm();
    return TEST_SUMMARY();
}
