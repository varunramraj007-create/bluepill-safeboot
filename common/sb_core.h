/*
 * sb_core.h - the bootloader's update logic, without any hardware.
 *
 * firmware/bootloader/main.c feeds it packets from the UART.
 * linux/tools/fake_bootloader.c feeds it packets from a pseudo-terminal.
 * linux/tests/test_core.c calls it directly. Same code in all three.
 */
#ifndef SB_CORE_H
#define SB_CORE_H

#include <stdint.h>

#include "sb_flash.h"
#include "sb_image.h"

#define SB_BOOTLOADER_VERSION SB_VERSION(1, 0, 0)

/* HELLO reply: status, protocol version, bootloader version (u32) */
#define SB_HELLO_REPLY_LEN 6u

/* INFO reply layout */
#define SB_INFO_HAVE_STATE 1u /* 1 if a boot record was found */
#define SB_INFO_ACTIVE 2u
#define SB_INFO_PENDING 3u
#define SB_INFO_ATTEMPTS 4u
#define SB_INFO_FAILED 5u
#define SB_INFO_SLOTS 6u      /* then one block per slot: */
#define SB_INFO_SLOT_LEN 25u  /*   valid(1) version(4) size(4) name(16) */
#define SB_INFO_REPLY_LEN (SB_INFO_SLOTS + 2u * SB_INFO_SLOT_LEN)

typedef struct {
    const sb_flash_t *flash;
    int busy_slot;           /* slot being written, -1 if none */
    sb_image_header_t hdr;   /* header of the image being written */
    uint32_t written;        /* app bytes received so far */
    uint32_t last_offset;    /* offset of the last DATA packet */
    int boot_requested;      /* set by BOOT; the caller then resets */
} sb_core_t;

void sb_core_init(sb_core_t *c, const sb_flash_t *flash);

/* Handle one request. Writes the reply payload (first byte = status) into
 * reply, which must hold SB_MAX_PAYLOAD bytes. Returns the reply length.
 * The reply's command byte is cmd | SB_REPLY_FLAG. */
uint16_t sb_core_handle(sb_core_t *c, uint8_t cmd, const uint8_t *req,
                        uint16_t len, uint8_t *reply);

#endif /* SB_CORE_H */
