/*
 * image_file.c - .sbi files (see image_file.h).
 */
#include "image_file.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sb_crc.h"

int version_parse(const char *text, uint32_t *out)
{
    unsigned major, minor, patch;
    char extra;
    if (sscanf(text, "%u.%u.%u%c", &major, &minor, &patch, &extra) != 3 ||
        major > 0xFFFFu || minor > 0xFFu || patch > 0xFFu) {
        return -1;
    }
    *out = SB_VERSION(major, minor, patch);
    return 0;
}

void version_format(uint32_t version, char *buf, size_t len)
{
    snprintf(buf, len, "%u.%u.%u", (unsigned)SB_VERSION_MAJOR(version),
             (unsigned)SB_VERSION_MINOR(version),
             (unsigned)SB_VERSION_PATCH(version));
}

int image_file_load(const char *path, image_file_t *img, char *err, size_t errlen)
{
    img->data = NULL;
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(err, errlen, "%s: %s", path, strerror(errno));
        return -1;
    }
    if (fread(&img->hdr, 1, SB_HEADER_SIZE, f) != SB_HEADER_SIZE) {
        snprintf(err, errlen, "%s: too short to be a firmware image", path);
        fclose(f);
        return -1;
    }
    sb_header_status_t st = sb_header_check(&img->hdr);
    if (st != SB_HDR_OK) {
        snprintf(err, errlen, "%s: %s", path, sb_header_status_str(st));
        fclose(f);
        return -1;
    }
    img->data = malloc(img->hdr.size + 1u);
    if (img->data == NULL) {
        snprintf(err, errlen, "out of memory");
        fclose(f);
        return -1;
    }
    size_t got = fread(img->data, 1, img->hdr.size + 1u, f);
    fclose(f);
    if (got != img->hdr.size) {
        snprintf(err, errlen, "%s: header says %u bytes but file has %zu",
                 path, (unsigned)img->hdr.size, got);
        image_file_free(img);
        return -1;
    }
    if (sb_crc32_update(0, img->data, img->hdr.size) != img->hdr.crc32) {
        snprintf(err, errlen, "%s: data damaged (CRC32 mismatch)", path);
        image_file_free(img);
        return -1;
    }
    return 0;
}

void image_file_free(image_file_t *img)
{
    free(img->data);
    img->data = NULL;
}

int image_file_create(const char *path, const uint8_t *data, uint32_t size,
                      uint32_t load_addr, uint32_t version, const char *name,
                      char *err, size_t errlen)
{
    sb_image_header_t h;
    memset(&h, 0, sizeof(h));
    h.load_addr = load_addr;
    h.size = size;
    h.crc32 = sb_crc32_update(0, data, size);
    h.version = version;
    if (strlen(name) >= SB_NAME_LEN) {
        snprintf(err, errlen, "name '%s' is longer than %d characters", name,
                 SB_NAME_LEN - 1);
        return -1;
    }
    strncpy(h.name, name, SB_NAME_LEN - 1);
    sb_header_seal(&h);

    sb_header_status_t st = sb_header_check(&h);
    if (st != SB_HDR_OK) {
        snprintf(err, errlen, "%s", sb_header_status_str(st));
        return -1;
    }
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        snprintf(err, errlen, "%s: %s", path, strerror(errno));
        return -1;
    }
    int ok = fwrite(&h, 1, SB_HEADER_SIZE, f) == SB_HEADER_SIZE &&
             fwrite(data, 1, size, f) == size;
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        snprintf(err, errlen, "%s: write failed", path);
        return -1;
    }
    return 0;
}
