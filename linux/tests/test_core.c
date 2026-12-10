/*
 * test_core.c - the bootloader's request handling (sb_core.c): the
 * happy path and every way a bad or broken transfer must be refused.
 */
#include <string.h>

#include "flash_sim.h"
#include "sb_boot.h"
#include "sb_core.h"
#include "sim_helpers.h"
#include "test_util.h"

#define V1 SB_VERSION(1, 0, 0)

static uint8_t app[FAKE_APP_MAX];

static void test_hello_info(void)
{
    TEST("HELLO and INFO on an empty board");
    const sb_flash_t *f = flash_sim_init();
    sb_core_t c;
    sb_core_init(&c, f);
    uint8_t r[SB_MAX_PAYLOAD];
    CHECK_EQ(sb_core_handle(&c, SB_CMD_HELLO, NULL, 0, r), SB_HELLO_REPLY_LEN);
    CHECK_EQ(r[0], SB_OK);
    CHECK_EQ(sb_get_u32(&r[2]), SB_BOOTLOADER_VERSION);

    CHECK_EQ(sb_core_handle(&c, SB_CMD_INFO, NULL, 0, r), SB_INFO_REPLY_LEN);
    CHECK_EQ(r[SB_INFO_HAVE_STATE], 0);
    CHECK_EQ(r[SB_INFO_SLOTS], 0);                    /* slot A empty */
    CHECK_EQ(r[SB_INFO_SLOTS + SB_INFO_SLOT_LEN], 0); /* slot B empty */

    TEST("unknown command");
    CHECK_EQ(core_simple(&c, 0x55, NULL, 0), SB_ERR_UNKNOWN_CMD);
}

static void test_full_update(void)
{
    TEST("full update, odd size, then INFO shows it as pending");
    const sb_flash_t *f = flash_sim_init();
    CHECK_EQ(install(f, 1, SB_VERSION(2, 3, 4), 1001, 3), SB_OK);
    sb_core_t c;
    sb_core_init(&c, f);
    uint8_t r[SB_MAX_PAYLOAD];
    sb_core_handle(&c, SB_CMD_INFO, NULL, 0, r);
    const uint8_t *b = &r[SB_INFO_SLOTS + SB_INFO_SLOT_LEN];
    CHECK_EQ(b[0], 1);
    CHECK_EQ(sb_get_u32(&b[1]), SB_VERSION(2, 3, 4));
    CHECK_EQ(sb_get_u32(&b[5]), 1001);
    CHECK(memcmp(&b[9], "test", 5) == 0);
    CHECK_EQ(r[SB_INFO_PENDING], 1);
    CHECK_EQ(r[SB_INFO_ACTIVE], SB_SLOT_NONE);
}

static void test_begin_refusals(void)
{
    const sb_flash_t *f = flash_sim_init();
    sb_core_t c;
    sb_core_init(&c, f);
    make_app(app, 600, 0, 1);
    sb_image_header_t h = make_header(app, 600, 0, V1, "a");

    TEST("BEGIN: image linked for slot A cannot go into slot B");
    CHECK_EQ(core_begin(&c, 1, &h), SB_ERR_BAD_SLOT);
    TEST("BEGIN: slot number out of range");
    CHECK_EQ(core_begin(&c, 2, &h), SB_ERR_BAD_SLOT);
    TEST("BEGIN: damaged header");
    sb_image_header_t bad = h;
    bad.size++;
    CHECK_EQ(core_begin(&c, 0, &bad), SB_ERR_BAD_HEADER);
    TEST("BEGIN: wrong length");
    CHECK_EQ(core_simple(&c, SB_CMD_BEGIN, app, 5), SB_ERR_BAD_LENGTH);

    TEST("BEGIN: the active (confirmed) slot is never overwritten");
    CHECK_EQ(install(f, 0, V1, 600, 1), SB_OK);
    CHECK_EQ(sb_confirm(f, 0), 1);
    CHECK_EQ(core_begin(&c, 0, &h), SB_ERR_SLOT_IN_USE);
    CHECK_EQ(sb_slot_verify(f, 0, NULL), 1); /* still intact */
}

static void test_data_rules(void)
{
    const sb_flash_t *f = flash_sim_init();
    sb_core_t c;
    sb_core_init(&c, f);
    make_app(app, 1000, 1, 4);
    sb_image_header_t h = make_header(app, 1000, 1, V1, "b");

    TEST("DATA/END before BEGIN");
    CHECK_EQ(core_data(&c, 0, app, 16), SB_ERR_NO_TRANSFER);
    CHECK_EQ(core_simple(&c, SB_CMD_END, NULL, 0), SB_ERR_NO_TRANSFER);

    CHECK_EQ(core_begin(&c, 1, &h), SB_OK);
    TEST("DATA out of order is refused");
    CHECK_EQ(core_data(&c, 256, app + 256, 256), SB_ERR_BAD_OFFSET);
    TEST("odd-sized chunk in the middle is refused");
    CHECK_EQ(core_data(&c, 0, app, 255), SB_ERR_BAD_LENGTH);

    CHECK_EQ(core_data(&c, 0, app, 256), SB_OK);
    TEST("the same chunk again (lost reply, Linux retried) is OK, written once");
    CHECK_EQ(core_data(&c, 0, app, 256), SB_OK);
    CHECK_EQ(c.written, 256);

    TEST("END before all bytes arrived");
    CHECK_EQ(core_simple(&c, SB_CMD_END, NULL, 0), SB_ERR_INCOMPLETE);
    TEST("DATA past the end");
    CHECK_EQ(core_data(&c, 256, app + 256, 256), SB_OK);
    CHECK_EQ(core_data(&c, 512, app + 512, 256), SB_OK);
    CHECK_EQ(core_data(&c, 768, app + 768, 256), SB_ERR_BAD_OFFSET);
    CHECK_EQ(core_data(&c, 768, app + 768, 232), SB_OK);
    CHECK_EQ(core_simple(&c, SB_CMD_END, NULL, 0), SB_OK);
    CHECK_EQ(sb_slot_verify(f, 1, NULL), 1);
}

static void test_crc_mismatch(void)
{
    TEST("bytes that don't match the header CRC: END refuses, slot stays invalid");
    const sb_flash_t *f = flash_sim_init();
    sb_core_t c;
    sb_core_init(&c, f);
    make_app(app, 512, 0, 7);
    sb_image_header_t h = make_header(app, 512, 0, V1, "a");
    app[100] ^= 0xFFu; /* "damaged on the way" */
    CHECK_EQ(core_begin(&c, 0, &h), SB_OK);
    CHECK_EQ(core_data(&c, 0, app, 256), SB_OK);
    CHECK_EQ(core_data(&c, 256, app + 256, 256), SB_OK);
    CHECK_EQ(core_simple(&c, SB_CMD_END, NULL, 0), SB_ERR_CRC);
    CHECK_EQ(sb_slot_verify(f, 0, NULL), 0);
    sb_state_t s;
    CHECK_EQ(sb_state_load(f, &s), 0); /* not marked pending either */
}

static void test_set_active_and_boot(void)
{
    const sb_flash_t *f = flash_sim_init();
    sb_core_t c;
    sb_core_init(&c, f);
    uint8_t slot = 1;

    TEST("SET_ACTIVE on an empty slot is refused");
    CHECK_EQ(core_simple(&c, SB_CMD_SET_ACTIVE, &slot, 1), SB_ERR_INVALID_IMAGE);

    TEST("SET_ACTIVE (manual rollback) clears pending and failed");
    CHECK_EQ(install(f, 0, V1, 400, 1), SB_OK);
    CHECK_EQ(sb_confirm(f, 0), 1);
    CHECK_EQ(install(f, 1, SB_VERSION(2, 0, 0), 400, 2), SB_OK);
    slot = 0;
    CHECK_EQ(core_simple(&c, SB_CMD_SET_ACTIVE, &slot, 1), SB_OK);
    sb_state_t s;
    CHECK_EQ(sb_state_load(f, &s), 1);
    CHECK_EQ(s.active, 0);
    CHECK_EQ(s.pending, SB_SLOT_NONE);

    TEST("BOOT sets the flag the main loop acts on");
    CHECK_EQ(core_simple(&c, SB_CMD_BOOT, NULL, 0), SB_OK);
    CHECK_EQ(c.boot_requested, 1);
}

int main(void)
{
    test_hello_info();
    test_full_update();
    test_begin_refusals();
    test_data_rules();
    test_crc_mismatch();
    test_set_active_and_boot();
    return TEST_SUMMARY();
}
