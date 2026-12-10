/*
 * test_packet.c - CRCs and the packet encoder/parser.
 */
#include <string.h>

#include "sb_crc.h"
#include "sb_packet.h"
#include "test_util.h"

static int feed_all(sb_parser_t *p, const uint8_t *buf, size_t n)
{
    int packets = 0;
    for (size_t i = 0; i < n; i++) {
        packets += sb_parser_feed(p, buf[i]);
    }
    return packets;
}

static void test_crc_check_values(void)
{
    TEST("CRC16 and CRC32 match the published check values");
    const uint8_t text[] = "123456789";
    CHECK_EQ(sb_crc16_update(SB_CRC16_INIT, text, 9), 0x29B1);
    CHECK_EQ(sb_crc32_update(0, text, 9), 0xCBF43926u);
    /* in two pieces: same answer */
    uint32_t c = sb_crc32_update(0, text, 4);
    CHECK_EQ(sb_crc32_update(c, text + 4, 5), 0xCBF43926u);
}

static void test_round_trip(void)
{
    TEST("encode -> parse gives back the same packet");
    uint8_t payload[SB_MAX_PAYLOAD];
    for (unsigned i = 0; i < sizeof(payload); i++) {
        payload[i] = (uint8_t)(i * 7u);
    }
    uint8_t buf[SB_MAX_PACKET];
    size_t n = sb_packet_encode(SB_CMD_DATA, payload, SB_MAX_PAYLOAD, buf, sizeof(buf));
    CHECK_EQ(n, SB_MAX_PAYLOAD + SB_PACKET_OVERHEAD);

    sb_parser_t p;
    sb_parser_init(&p);
    CHECK_EQ(feed_all(&p, buf, n), 1);
    CHECK_EQ(p.cmd, SB_CMD_DATA);
    CHECK_EQ(p.len, SB_MAX_PAYLOAD);
    CHECK(memcmp(p.payload, payload, SB_MAX_PAYLOAD) == 0);

    n = sb_packet_encode(SB_CMD_HELLO, NULL, 0, buf, sizeof(buf));
    CHECK_EQ(n, SB_PACKET_OVERHEAD);
    CHECK_EQ(feed_all(&p, buf, n), 1);
    CHECK_EQ(p.len, 0);
}

static void test_text_and_garbage_ignored(void)
{
    TEST("text before a packet is skipped (bootloader log lines)");
    uint8_t buf[64];
    const char *text = "[sb] bootloader 1.0.0\r\n";
    size_t t = strlen(text);
    memcpy(buf, text, t);
    size_t n = sb_packet_encode(SB_CMD_INFO, NULL, 0, buf + t, sizeof(buf) - t);
    sb_parser_t p;
    sb_parser_init(&p);
    CHECK_EQ(feed_all(&p, buf, t + n), 1);
    CHECK_EQ(p.cmd, SB_CMD_INFO);
}

static void test_damage_detected(void)
{
    TEST("a flipped bit is caught by the CRC");
    uint8_t payload[4] = {1, 2, 3, 4};
    uint8_t buf[32];
    size_t n = sb_packet_encode(SB_CMD_DATA, payload, 4, buf, sizeof(buf));
    sb_parser_t p;
    sb_parser_init(&p);
    for (size_t i = 1; i < n; i++) {
        uint8_t copy[32];
        memcpy(copy, buf, n);
        copy[i] ^= 0x10u;
        int got = feed_all(&p, copy, n);
        /* a damaged length byte may leave the parser waiting for more */
        CHECK_EQ(got, 0);
        sb_parser_init(&p);
    }

    TEST("oversized length is rejected, parser recovers");
    uint8_t bad[] = {SB_SOF, SB_CMD_DATA, 0xFF, 0xFF};
    sb_parser_init(&p);
    CHECK_EQ(feed_all(&p, bad, sizeof(bad)), 0);
    CHECK_EQ(p.bad_packets, 1);
    CHECK_EQ(feed_all(&p, buf, n), 1);
}

static void test_encode_limits(void)
{
    TEST("encode refuses payloads that don't fit");
    uint8_t buf[16];
    uint8_t payload[32] = {0};
    CHECK_EQ(sb_packet_encode(SB_CMD_DATA, payload, 32, buf, sizeof(buf)), 0);
    CHECK_EQ(sb_packet_encode(SB_CMD_DATA, payload, SB_MAX_PAYLOAD + 1, buf, 4096), 0);
}

static void test_u32_helpers(void)
{
    TEST("little-endian helpers");
    uint8_t b[4];
    sb_put_u32(b, 0x11223344u);
    CHECK(b[0] == 0x44 && b[1] == 0x33 && b[2] == 0x22 && b[3] == 0x11);
    CHECK_EQ(sb_get_u32(b), 0x11223344u);
}

int main(void)
{
    test_crc_check_values();
    test_round_trip();
    test_text_and_garbage_ignored();
    test_damage_detected();
    test_encode_limits();
    test_u32_helpers();
    return TEST_SUMMARY();
}
