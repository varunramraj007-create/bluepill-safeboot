/*
 * sb_image.c - check firmware headers and whole slots.
 */
#include "sb_image.h"

#include <stddef.h>

#include "sb_crc.h"

_Static_assert(sizeof(sb_image_header_t) == 40, "header must be 40 bytes");
_Static_assert(sizeof(sb_image_header_t) <= SB_HEADER_AREA, "header too big");

uint32_t sb_slot_addr(int slot)
{
    return (slot == 0) ? SB_SLOT_A_ADDR : SB_SLOT_B_ADDR;
}

uint32_t sb_slot_app_addr(int slot)
{
    return sb_slot_addr(slot) + SB_APP_OFFSET;
}

int sb_slot_of_app_addr(uint32_t addr)
{
    if (addr == sb_slot_app_addr(0)) {
        return 0;
    }
    if (addr == sb_slot_app_addr(1)) {
        return 1;
    }
    return -1;
}

char sb_slot_letter(int slot)
{
    if (slot == 0) {
        return 'A';
    }
    if (slot == 1) {
        return 'B';
    }
    return '-';
}

static uint32_t header_crc(const sb_image_header_t *h)
{
    return sb_crc32_update(0, (const uint8_t *)h,
                           offsetof(sb_image_header_t, header_crc));
}

void sb_header_seal(sb_image_header_t *h)
{
    h->magic = SB_IMAGE_MAGIC;
    h->header_crc = header_crc(h);
}

sb_header_status_t sb_header_check(const sb_image_header_t *h)
{
    if (h->magic != SB_IMAGE_MAGIC) {
        return SB_HDR_BAD_MAGIC;
    }
    if (h->header_crc != header_crc(h)) {
        return SB_HDR_BAD_CRC;
    }
    if (sb_slot_of_app_addr(h->load_addr) < 0) {
        return SB_HDR_BAD_ADDR;
    }
    if (h->size == 0u || h->size > SB_APP_MAX_SIZE) {
        return SB_HDR_BAD_SIZE;
    }
    for (int i = 0; i < SB_NAME_LEN; i++) {
        if (h->name[i] == '\0') {
            return SB_HDR_OK;
        }
    }
    return SB_HDR_BAD_NAME;
}

const char *sb_header_status_str(sb_header_status_t s)
{
    switch (s) {
    case SB_HDR_OK: return "ok";
    case SB_HDR_BAD_MAGIC: return "not a SafeBoot image (bad magic)";
    case SB_HDR_BAD_CRC: return "header damaged (bad header CRC)";
    case SB_HDR_BAD_ADDR: return "load address is not slot A or slot B";
    case SB_HDR_BAD_SIZE: return "size is 0 or larger than a slot";
    case SB_HDR_BAD_NAME: return "name is not NUL-terminated";
    }
    return "unknown";
}

int sb_slot_verify(const sb_flash_t *f, int slot, sb_image_header_t *out)
{
    sb_image_header_t h;
    const uint8_t *src = sb_flash_at(f, sb_slot_addr(slot));

    /* Copy byte by byte: works whatever the alignment of f->mem. */
    for (uint32_t i = 0; i < SB_HEADER_SIZE; i++) {
        ((uint8_t *)&h)[i] = src[i];
    }
    if (out != NULL) {
        *out = h;
    }
    if (sb_header_check(&h) != SB_HDR_OK) {
        return 0;
    }
    if (sb_slot_of_app_addr(h.load_addr) != slot) {
        return 0; /* linked for the other slot: it would crash here */
    }
    const uint8_t *app = sb_flash_at(f, sb_slot_app_addr(slot));
    return sb_crc32_update(0, app, h.size) == h.crc32;
}
