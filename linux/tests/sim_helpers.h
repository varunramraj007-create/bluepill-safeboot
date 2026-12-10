/*
 * sim_helpers.h - build fake firmware and push it through the REAL
 * bootloader core into the simulated flash. Shared by the tests.
 */
#ifndef SIM_HELPERS_H
#define SIM_HELPERS_H

#include <string.h>

#include "sb_core.h"
#include "sb_crc.h"
#include "sb_packet.h"

#define FAKE_APP_MAX 4096u

/* Pretend app bytes: a vector table pointing into the slot, then junk. */
static inline uint32_t make_app(uint8_t *buf, uint32_t size, int slot, uint8_t seed)
{
    for (uint32_t i = 0; i < size; i++) {
        buf[i] = (uint8_t)(seed + i * 31u);
    }
    sb_put_u32(&buf[0], SB_SHARED_RAM_ADDR);
    sb_put_u32(&buf[4], (sb_slot_app_addr(slot) + 0x100u) | 1u);
    return size;
}

static inline sb_image_header_t make_header(const uint8_t *app, uint32_t size,
                                     int slot, uint32_t version, const char *name)
{
    sb_image_header_t h;
    memset(&h, 0, sizeof(h));
    h.load_addr = sb_slot_app_addr(slot);
    h.size = size;
    h.crc32 = sb_crc32_update(0, app, size);
    h.version = version;
    strncpy(h.name, name, SB_NAME_LEN - 1);
    sb_header_seal(&h);
    return h;
}

static inline uint8_t core_begin(sb_core_t *c, int slot, const sb_image_header_t *h)
{
    uint8_t req[1 + sizeof(*h)];
    uint8_t reply[SB_MAX_PAYLOAD];
    req[0] = (uint8_t)slot;
    memcpy(&req[1], h, sizeof(*h));
    sb_core_handle(c, SB_CMD_BEGIN, req, sizeof(req), reply);
    return reply[0];
}

static inline uint8_t core_data(sb_core_t *c, uint32_t off, const uint8_t *d, uint32_t n)
{
    uint8_t req[SB_MAX_PAYLOAD];
    uint8_t reply[SB_MAX_PAYLOAD];
    sb_put_u32(req, off);
    memcpy(&req[4], d, n);
    sb_core_handle(c, SB_CMD_DATA, req, (uint16_t)(4u + n), reply);
    return reply[0];
}

static inline uint8_t core_simple(sb_core_t *c, uint8_t cmd, const uint8_t *req, uint16_t len)
{
    uint8_t reply[SB_MAX_PAYLOAD];
    sb_core_handle(c, cmd, req, len, reply);
    return reply[0];
}

/* Full BEGIN / DATA... / END. Returns the first non-OK status, or SB_OK. */
static inline uint8_t install(const sb_flash_t *f, int slot, uint32_t version,
                       uint32_t size, uint8_t seed)
{
    static uint8_t app[FAKE_APP_MAX];
    sb_core_t c;
    sb_core_init(&c, f);
    make_app(app, size, slot, seed);
    sb_image_header_t h = make_header(app, size, slot, version, "test");
    uint8_t st = core_begin(&c, slot, &h);
    for (uint32_t off = 0; st == SB_OK && off < size; off += SB_MAX_CHUNK) {
        uint32_t n = (size - off < SB_MAX_CHUNK) ? size - off : SB_MAX_CHUNK;
        st = core_data(&c, off, &app[off], n);
    }
    return (st == SB_OK) ? core_simple(&c, SB_CMD_END, NULL, 0) : st;
}

#endif /* SIM_HELPERS_H */
