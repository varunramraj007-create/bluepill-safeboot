/*
 * sb_image.h - the firmware image header and slot helpers.
 *
 * A firmware file (.sbi) on Linux is:   [40-byte header][app .bin bytes]
 * In flash, the header sits at the start of the slot's FIRST page and the
 * app bytes start one page later, so the app's vector table is 1 KB
 * aligned (the Cortex-M3 VTOR register needs at least 512-byte alignment
 * for the F103's 76-entry vector table).
 *
 * Both the Blue Pill (ARM Cortex-M3) and a PC (x86-64) are little-endian,
 * so the struct is written and read as raw bytes on both.
 */
#ifndef SB_IMAGE_H
#define SB_IMAGE_H

#include <stdint.h>

#include "sb_flash.h"

#define SB_IMAGE_MAGIC 0x31494253u /* bytes "SBI1" */
#define SB_NAME_LEN 16

typedef struct {
    uint32_t magic;           /* SB_IMAGE_MAGIC */
    uint32_t load_addr;       /* where the app's vector table must be */
    uint32_t size;            /* app bytes, without this header */
    uint32_t crc32;           /* CRC32 of the app bytes */
    uint32_t version;         /* major << 16 | minor << 8 | patch */
    char name[SB_NAME_LEN];   /* "sensors", always NUL-terminated */
    uint32_t header_crc;      /* CRC32 of all the fields above */
} sb_image_header_t;

#define SB_HEADER_SIZE ((uint32_t)sizeof(sb_image_header_t))

typedef enum {
    SB_HDR_OK = 0,
    SB_HDR_BAD_MAGIC,
    SB_HDR_BAD_CRC,
    SB_HDR_BAD_ADDR, /* load_addr is not the app address of slot A or B */
    SB_HDR_BAD_SIZE, /* 0 or bigger than a slot */
    SB_HDR_BAD_NAME  /* name not NUL-terminated */
} sb_header_status_t;

#define SB_VERSION(maj, min, pat) \
    (((uint32_t)(maj) << 16) | ((uint32_t)(min) << 8) | (uint32_t)(pat))
#define SB_VERSION_MAJOR(v) (((v) >> 16) & 0xFFFFu)
#define SB_VERSION_MINOR(v) (((v) >> 8) & 0xFFu)
#define SB_VERSION_PATCH(v) ((v)&0xFFu)

uint32_t sb_slot_addr(int slot);     /* header page of slot 0 (A) / 1 (B) */
uint32_t sb_slot_app_addr(int slot); /* vector table address */
int sb_slot_of_app_addr(uint32_t addr); /* 0, 1, or -1 if neither */
char sb_slot_letter(int slot);          /* 'A', 'B', or '-' */

/* Fill in header_crc. Call after setting every other field. */
void sb_header_seal(sb_image_header_t *h);
sb_header_status_t sb_header_check(const sb_image_header_t *h);
const char *sb_header_status_str(sb_header_status_t s);

/* Is there a complete, undamaged image in this slot? Checks the header,
 * that it was linked for THIS slot, and the CRC32 of every app byte.
 * Copies the header to *out if out is not NULL. Returns 1 if valid. */
int sb_slot_verify(const sb_flash_t *f, int slot, sb_image_header_t *out);

#endif /* SB_IMAGE_H */
