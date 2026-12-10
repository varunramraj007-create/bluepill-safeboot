/*
 * sb_core.c - what the bootloader does with each request.
 *
 * The order of writes is the whole trick of a safe update:
 *
 *   BEGIN  erase the header page FIRST  -> the old image is now invalid
 *   DATA   program the app bytes, chunk by chunk, read back each one
 *   END    check the CRC32 of everything in flash, THEN write the header
 *          ("commit"), THEN add a boot record "pending = this slot"
 *
 * Power can fail between any two steps. The slot is valid only once its
 * header is written, and the header is written only after every byte is
 * proven correct. A half-finished update is never booted. The other slot
 * is never touched, so the board still has its old, working firmware.
 */
#include "sb_core.h"

#include "sb_boot.h"
#include "sb_crc.h"
#include "sb_packet.h"

void sb_core_init(sb_core_t *c, const sb_flash_t *flash)
{
    c->flash = flash;
    c->busy_slot = -1;
    c->written = 0;
    c->last_offset = 0xFFFFFFFFu;
    c->boot_requested = 0;
}

static uint16_t handle_hello(uint8_t *reply)
{
    reply[0] = SB_OK;
    reply[1] = SB_PROTOCOL_VERSION;
    sb_put_u32(&reply[2], SB_BOOTLOADER_VERSION);
    return SB_HELLO_REPLY_LEN;
}

static uint16_t handle_info(const sb_core_t *c, uint8_t *reply)
{
    sb_state_t s;
    int have = sb_state_load(c->flash, &s);
    if (!have) {
        s = sb_state_fresh();
    }
    reply[0] = SB_OK;
    reply[SB_INFO_HAVE_STATE] = (uint8_t)have;
    reply[SB_INFO_ACTIVE] = s.active;
    reply[SB_INFO_PENDING] = s.pending;
    reply[SB_INFO_ATTEMPTS] = s.attempts;
    reply[SB_INFO_FAILED] = s.failed;

    for (int slot = 0; slot < SB_SLOT_COUNT; slot++) {
        uint8_t *p = &reply[SB_INFO_SLOTS + (uint32_t)slot * SB_INFO_SLOT_LEN];
        sb_image_header_t h;
        int valid = sb_slot_verify(c->flash, slot, &h);
        p[0] = (uint8_t)valid;
        sb_put_u32(&p[1], valid ? h.version : 0u);
        sb_put_u32(&p[5], valid ? h.size : 0u);
        for (int i = 0; i < SB_NAME_LEN; i++) {
            p[9 + i] = valid ? (uint8_t)h.name[i] : 0u;
        }
    }
    return SB_INFO_REPLY_LEN;
}

static uint8_t erase_slot(const sb_flash_t *f, int slot, uint32_t app_size)
{
    uint32_t base = sb_slot_addr(slot);
    uint32_t bytes = SB_APP_OFFSET + app_size;
    uint32_t pages = (bytes + SB_PAGE_SIZE - 1u) / SB_PAGE_SIZE;

    /* Page 0 of the slot is the header page: erased first. */
    for (uint32_t i = 0; i < pages; i++) {
        if (f->erase_page(base + i * SB_PAGE_SIZE) != 0) {
            return SB_ERR_FLASH;
        }
    }
    return SB_OK;
}

static uint8_t handle_begin(sb_core_t *c, const uint8_t *req, uint16_t len)
{
    if (len != 1u + SB_HEADER_SIZE) {
        return SB_ERR_BAD_LENGTH;
    }
    int slot = req[0];
    if (slot >= SB_SLOT_COUNT) {
        return SB_ERR_BAD_SLOT;
    }
    sb_image_header_t h;
    for (uint32_t i = 0; i < SB_HEADER_SIZE; i++) {
        ((uint8_t *)&h)[i] = req[1 + i];
    }
    if (sb_header_check(&h) != SB_HDR_OK) {
        return SB_ERR_BAD_HEADER;
    }
    if (sb_slot_of_app_addr(h.load_addr) != slot) {
        return SB_ERR_BAD_SLOT;
    }
    sb_state_t s;
    if (sb_state_load(c->flash, &s) && s.active == slot &&
        sb_slot_verify(c->flash, slot, NULL)) {
        return SB_ERR_SLOT_IN_USE; /* never destroy the known-good image */
    }

    c->busy_slot = -1;
    uint8_t status = erase_slot(c->flash, slot, h.size);
    if (status != SB_OK) {
        return status;
    }
    c->busy_slot = slot;
    c->hdr = h;
    c->written = 0;
    c->last_offset = 0xFFFFFFFFu;
    return SB_OK;
}

static int same_bytes(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        if (a[i] != b[i]) {
            return 0;
        }
    }
    return 1;
}

static uint8_t handle_data(sb_core_t *c, const uint8_t *req, uint16_t len)
{
    if (c->busy_slot < 0) {
        return SB_ERR_NO_TRANSFER;
    }
    if (len < 5u || len > 4u + SB_MAX_CHUNK) {
        return SB_ERR_BAD_LENGTH;
    }
    uint32_t offset = sb_get_u32(req);
    uint32_t n = (uint32_t)len - 4u;

    /* Our OK reply got lost and Linux sent the same chunk again. */
    if (offset == c->last_offset && offset + n == c->written) {
        return SB_OK;
    }
    if (offset != c->written || offset + n > c->hdr.size) {
        return SB_ERR_BAD_OFFSET;
    }
    int last_chunk = (offset + n == c->hdr.size);
    if ((n & 1u) && !last_chunk) {
        return SB_ERR_BAD_LENGTH; /* flash is written 2 bytes at a time */
    }

    uint8_t buf[SB_MAX_CHUNK];
    uint32_t padded = (n + 1u) & ~1u;
    for (uint32_t i = 0; i < padded; i++) {
        buf[i] = (i < n) ? req[4 + i] : 0xFFu;
    }
    uint32_t addr = sb_slot_app_addr(c->busy_slot) + offset;
    if (c->flash->program(addr, buf, padded) != 0 ||
        !same_bytes(sb_flash_at(c->flash, addr), buf, padded)) {
        return SB_ERR_FLASH;
    }
    c->last_offset = offset;
    c->written += n;
    return SB_OK;
}

static uint8_t handle_end(sb_core_t *c)
{
    if (c->busy_slot < 0) {
        return SB_ERR_NO_TRANSFER;
    }
    if (c->written != c->hdr.size) {
        return SB_ERR_INCOMPLETE;
    }
    int slot = c->busy_slot;
    c->busy_slot = -1;

    const uint8_t *app = sb_flash_at(c->flash, sb_slot_app_addr(slot));
    if (sb_crc32_update(0, app, c->hdr.size) != c->hdr.crc32) {
        return SB_ERR_CRC;
    }
    /* COMMIT: from this moment the slot holds a valid image. */
    if (c->flash->program(sb_slot_addr(slot), (const uint8_t *)&c->hdr,
                          SB_HEADER_SIZE) != 0 ||
        !sb_slot_verify(c->flash, slot, NULL)) {
        return SB_ERR_FLASH;
    }

    sb_state_t s;
    if (!sb_state_load(c->flash, &s)) {
        s = sb_state_fresh();
    }
    s.pending = (uint8_t)slot;
    s.attempts = 0;
    if (s.failed == slot) {
        s.failed = SB_SLOT_NONE;
    }
    return (sb_state_save(c->flash, &s) == 0) ? SB_OK : SB_ERR_FLASH;
}

static uint8_t handle_set_active(sb_core_t *c, const uint8_t *req, uint16_t len)
{
    if (len != 1u) {
        return SB_ERR_BAD_LENGTH;
    }
    int slot = req[0];
    if (slot >= SB_SLOT_COUNT) {
        return SB_ERR_BAD_SLOT;
    }
    if (!sb_slot_verify(c->flash, slot, NULL)) {
        return SB_ERR_INVALID_IMAGE;
    }
    sb_state_t s;
    if (!sb_state_load(c->flash, &s)) {
        s = sb_state_fresh();
    }
    s.active = (uint8_t)slot;
    s.pending = SB_SLOT_NONE;
    s.attempts = 0;
    if (s.failed == slot) {
        s.failed = SB_SLOT_NONE;
    }
    return (sb_state_save(c->flash, &s) == 0) ? SB_OK : SB_ERR_FLASH;
}

uint16_t sb_core_handle(sb_core_t *c, uint8_t cmd, const uint8_t *req,
                        uint16_t len, uint8_t *reply)
{
    switch (cmd) {
    case SB_CMD_HELLO:
        return handle_hello(reply);
    case SB_CMD_INFO:
        return handle_info(c, reply);
    case SB_CMD_BEGIN:
        reply[0] = handle_begin(c, req, len);
        return 1;
    case SB_CMD_DATA:
        reply[0] = handle_data(c, req, len);
        return 1;
    case SB_CMD_END:
        reply[0] = handle_end(c);
        return 1;
    case SB_CMD_BOOT:
        c->boot_requested = 1;
        reply[0] = SB_OK;
        return 1;
    case SB_CMD_SET_ACTIVE:
        reply[0] = handle_set_active(c, req, len);
        return 1;
    default:
        reply[0] = SB_ERR_UNKNOWN_CMD;
        return 1;
    }
}
