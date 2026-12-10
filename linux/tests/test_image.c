/*
 * test_image.c - image headers, slot addresses, slot verification, and
 * the .sbi file reader/writer.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "flash_sim.h"
#include "image_file.h"
#include "sb_image.h"
#include "sim_helpers.h"
#include "test_util.h"

static void test_layout(void)
{
    TEST("memory map adds up");
    CHECK_EQ(sb_slot_app_addr(0), 0x08002C00u);
    CHECK_EQ(sb_slot_app_addr(1), 0x08009800u);
    CHECK_EQ(SB_SLOT_B_ADDR + SB_SLOT_SIZE, SB_FLASH_BASE + SB_FLASH_SIZE);
    CHECK_EQ(SB_SLOT_A_ADDR + SB_SLOT_SIZE, SB_SLOT_B_ADDR);
    CHECK_EQ(SB_STATE_ADDR + SB_STATE_PAGES * SB_PAGE_SIZE, SB_SLOT_A_ADDR);
    CHECK_EQ(SB_BOOTLOADER_ADDR + SB_BOOTLOADER_SIZE, SB_STATE_ADDR);
    CHECK_EQ(sb_slot_app_addr(0) % 512u, 0); /* VTOR alignment */
    CHECK_EQ(sb_slot_app_addr(1) % 512u, 0);
    CHECK_EQ(sb_slot_of_app_addr(0x08002C00u), 0);
    CHECK_EQ(sb_slot_of_app_addr(0x08009800u), 1);
    CHECK_EQ(sb_slot_of_app_addr(0x08002800u), -1);
}

static void test_header_check(void)
{
    TEST("header check catches each kind of problem");
    uint8_t app[64];
    make_app(app, sizeof(app), 0, 1);
    sb_image_header_t h = make_header(app, sizeof(app), 0, SB_VERSION(1, 2, 3), "x");
    CHECK_EQ(sb_header_check(&h), SB_HDR_OK);

    sb_image_header_t bad = h;
    bad.magic = 0;
    CHECK_EQ(sb_header_check(&bad), SB_HDR_BAD_MAGIC);

    bad = h;
    bad.version++; /* changed after sealing */
    CHECK_EQ(sb_header_check(&bad), SB_HDR_BAD_CRC);

    bad = h;
    bad.load_addr = 0x08000000u;
    sb_header_seal(&bad);
    CHECK_EQ(sb_header_check(&bad), SB_HDR_BAD_ADDR);

    bad = h;
    bad.size = SB_APP_MAX_SIZE + 1u;
    sb_header_seal(&bad);
    CHECK_EQ(sb_header_check(&bad), SB_HDR_BAD_SIZE);

    bad = h;
    memset(bad.name, 'a', SB_NAME_LEN);
    sb_header_seal(&bad);
    CHECK_EQ(sb_header_check(&bad), SB_HDR_BAD_NAME);
}

static void test_slot_verify(void)
{
    TEST("slot verify: empty, valid, then one damaged byte");
    const sb_flash_t *f = flash_sim_init();
    CHECK_EQ(sb_slot_verify(f, 0, NULL), 0);
    CHECK_EQ(install(f, 0, SB_VERSION(1, 0, 0), 1000, 5), SB_OK);
    sb_image_header_t h;
    CHECK_EQ(sb_slot_verify(f, 0, &h), 1);
    CHECK_EQ(h.size, 1000);
    CHECK_EQ(sb_slot_verify(f, 1, NULL), 0);

    flash_sim_bytes()[sb_slot_app_addr(0) - SB_FLASH_BASE + 500] ^= 1u;
    CHECK_EQ(sb_slot_verify(f, 0, NULL), 0);
}

static void test_file_round_trip(void)
{
    TEST(".sbi file: create, load, detect damage");
    const char *path = "build/test_image.sbi";
    uint8_t app[300];
    make_app(app, sizeof(app), 1, 9);
    char err[256];
    CHECK_EQ(image_file_create(path, app, sizeof(app), sb_slot_app_addr(1),
                               SB_VERSION(2, 1, 0), "sensors", err, sizeof(err)), 0);

    image_file_t img;
    CHECK_EQ(image_file_load(path, &img, err, sizeof(err)), 0);
    CHECK_EQ(img.hdr.size, sizeof(app));
    CHECK_EQ(img.hdr.version, SB_VERSION(2, 1, 0));
    CHECK(strcmp(img.hdr.name, "sensors") == 0);
    CHECK(memcmp(img.data, app, sizeof(app)) == 0);
    image_file_free(&img);

    /* damage one data byte in the file */
    FILE *f = fopen(path, "r+b");
    fseek(f, (long)SB_HEADER_SIZE + 10, SEEK_SET);
    fputc(0x00, f);
    fputc(0x00, f);
    fclose(f);
    CHECK_EQ(image_file_load(path, &img, err, sizeof(err)), -1);
    CHECK(strstr(err, "CRC32") != NULL);

    CHECK_EQ(image_file_create(path, app, sizeof(app), sb_slot_app_addr(1),
                               1, "a-name-that-is-far-too-long", err, sizeof(err)), -1);
    remove(path);
}

static void test_versions(void)
{
    TEST("version text <-> number");
    uint32_t v;
    char buf[16];
    CHECK_EQ(version_parse("1.2.3", &v), 0);
    CHECK_EQ(v, SB_VERSION(1, 2, 3));
    version_format(v, buf, sizeof(buf));
    CHECK(strcmp(buf, "1.2.3") == 0);
    CHECK_EQ(version_parse("1.2", &v), -1);
    CHECK_EQ(version_parse("1.2.300", &v), -1);
    CHECK_EQ(version_parse("1.2.3x", &v), -1);
    CHECK(SB_VERSION(2, 0, 0) > SB_VERSION(1, 255, 255));
}

int main(void)
{
    test_layout();
    test_header_check();
    test_slot_verify();
    test_file_round_trip();
    test_versions();
    return TEST_SUMMARY();
}
