/*
 * sbimage - wrap a raw firmware .bin into a SafeBoot image (.sbi).
 *
 *   sbimage create --slot A --version 1.0.0 --name blink app.bin app.A.sbi
 *   sbimage show app.A.sbi [more.sbi ...]
 *
 * "create" also looks INSIDE the .bin: word 0 of an ARM vector table is
 * the initial stack pointer, word 1 the address of Reset_Handler. If the
 * reset address is not inside the slot, the .bin was linked for the other
 * slot and would crash, so we refuse to build the image.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "image_file.h"
#include "sb_packet.h"

static void usage(void)
{
    fprintf(stderr,
            "usage:\n"
            "  sbimage create --slot A|B --version X.Y.Z --name NAME IN.bin OUT.sbi\n"
            "  sbimage show FILE.sbi [FILE.sbi ...]\n");
}

static uint8_t *read_whole_file(const char *path, uint32_t *size)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        perror(path);
        return NULL;
    }
    uint8_t *buf = malloc(SB_APP_MAX_SIZE + 1u);
    size_t n = buf ? fread(buf, 1, SB_APP_MAX_SIZE + 1u, f) : 0;
    fclose(f);
    if (buf == NULL || n == 0 || n > SB_APP_MAX_SIZE) {
        fprintf(stderr, "%s: must be 1..%u bytes\n", path, SB_APP_MAX_SIZE);
        free(buf);
        return NULL;
    }
    *size = (uint32_t)n;
    return buf;
}

static int check_vector_table(const uint8_t *bin, uint32_t size, int slot)
{
    if (size < 8u) {
        fprintf(stderr, "error: .bin too small to hold a vector table\n");
        return -1;
    }
    uint32_t sp = sb_get_u32(&bin[0]);
    uint32_t reset = sb_get_u32(&bin[4]) & ~1u; /* bit 0 = Thumb mode */
    uint32_t start = sb_slot_app_addr(slot);

    if (sp < SB_RAM_BASE || sp > SB_SHARED_RAM_ADDR) {
        fprintf(stderr, "error: initial stack pointer 0x%08X is not in RAM\n",
                (unsigned)sp);
        return -1;
    }
    if (reset < start || reset >= start + size) {
        fprintf(stderr,
                "error: Reset_Handler is at 0x%08X, outside slot %c "
                "(0x%08X..0x%08X).\n       Was the .bin linked for the other slot?\n",
                (unsigned)reset, sb_slot_letter(slot), (unsigned)start,
                (unsigned)(start + size));
        return -1;
    }
    return 0;
}

static int cmd_create(int argc, char **argv)
{
    int slot = -1;
    uint32_t version = 0;
    const char *name = NULL;
    int have_version = 0;
    int i = 0;

    for (; i < argc && strncmp(argv[i], "--", 2) == 0; i += 2) {
        if (i + 1 >= argc) {
            usage();
            return 2;
        }
        if (strcmp(argv[i], "--slot") == 0) {
            slot = (argv[i + 1][0] == 'A' || argv[i + 1][0] == 'a') ? 0
                 : (argv[i + 1][0] == 'B' || argv[i + 1][0] == 'b') ? 1 : -1;
        } else if (strcmp(argv[i], "--version") == 0) {
            have_version = (version_parse(argv[i + 1], &version) == 0);
        } else if (strcmp(argv[i], "--name") == 0) {
            name = argv[i + 1];
        } else {
            usage();
            return 2;
        }
    }
    if (slot < 0 || !have_version || name == NULL || argc - i != 2) {
        usage();
        return 2;
    }

    uint32_t size;
    uint8_t *bin = read_whole_file(argv[i], &size);
    if (bin == NULL) {
        return 1;
    }
    char err[256];
    int rc = 1;
    if (check_vector_table(bin, size, slot) == 0) {
        if (image_file_create(argv[i + 1], bin, size, sb_slot_app_addr(slot),
                              version, name, err, sizeof(err)) == 0) {
            char v[16];
            version_format(version, v, sizeof(v));
            printf("%s: %s %s for slot %c, %u bytes\n", argv[i + 1], name, v,
                   sb_slot_letter(slot), (unsigned)size);
            rc = 0;
        } else {
            fprintf(stderr, "error: %s\n", err);
        }
    }
    free(bin);
    return rc;
}

static int cmd_show(int argc, char **argv)
{
    int rc = 0;
    for (int i = 0; i < argc; i++) {
        image_file_t img;
        char err[256];
        if (image_file_load(argv[i], &img, err, sizeof(err)) != 0) {
            fprintf(stderr, "%s\n", err);
            rc = 1;
            continue;
        }
        char v[16];
        version_format(img.hdr.version, v, sizeof(v));
        printf("%s\n  name     %s\n  version  %s\n  slot     %c (app at 0x%08X)\n"
               "  size     %u bytes\n  crc32    0x%08X\n",
               argv[i], img.hdr.name, v,
               sb_slot_letter(sb_slot_of_app_addr(img.hdr.load_addr)),
               (unsigned)img.hdr.load_addr, (unsigned)img.hdr.size,
               (unsigned)img.hdr.crc32);
        image_file_free(&img);
    }
    return rc;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "create") == 0) {
        return cmd_create(argc - 2, argv + 2);
    }
    if (argc >= 3 && strcmp(argv[1], "show") == 0) {
        return cmd_show(argc - 2, argv + 2);
    }
    usage();
    return 2;
}
