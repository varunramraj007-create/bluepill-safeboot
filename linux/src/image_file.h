/*
 * image_file.h - read and write .sbi firmware files: [header][app bytes].
 * Plain C stdio only, so sbimage also builds on any OS.
 */
#ifndef IMAGE_FILE_H
#define IMAGE_FILE_H

#include <stddef.h>
#include <stdint.h>

#include "sb_image.h"

typedef struct {
    sb_image_header_t hdr;
    uint8_t *data; /* hdr.size bytes, malloc'd */
} image_file_t;

/* Loads and fully checks a .sbi file (header + CRC32 of the data).
 * On error returns -1 and writes a message into err. */
int image_file_load(const char *path, image_file_t *img, char *err, size_t errlen);
void image_file_free(image_file_t *img);

/* Builds a sealed header for app bytes and writes the .sbi file. */
int image_file_create(const char *path, const uint8_t *data, uint32_t size,
                      uint32_t load_addr, uint32_t version, const char *name,
                      char *err, size_t errlen);

/* "1.2.3" <-> SB_VERSION(1,2,3). parse returns 0 on success. */
int version_parse(const char *text, uint32_t *out);
void version_format(uint32_t version, char *buf, size_t len);

#endif /* IMAGE_FILE_H */
