/* Oracle replayer: run one ported routine over pinned full
 * work-RAM images and dump the post-call work RAM.
 * Usage: dump_oracle <routine> <inputs> <outputs>.
 * Each record is a full 8 KB work-RAM image staged verbatim
 * at image + 0x400000; the dump is the same 8 KB region
 * after the call. Gate bytes ride in fixed image cells
 * documented per routine in tests/oracle/gen_oracle.py.
 * No ROM blob is needed: every byte the port reads is
 * pinned in the record (ROM-derived seam constants are
 * baked into the staging spec with their ROM addresses).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "slots.h"

#define WORK_BASE 0x400000u
#define WORK_SIZE 0x2000u
#define IMG_SIZE 0x40C000u

static uint8_t *image;

static uint16_t get16(uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)image[off] << 8) | image[off + 1]);
}

static void run_15bd0(void)
{
    struct sis_kill k;
    uint8_t *slot = image + 0x4009A4u;

    memset(&k, 0, sizeof k);
    k.q = 0x4003BCu;
    k.t1 = 0x400440u;
    k.cnt = 0x400396u;
    k.accflag = 0x40039Cu;
    k.t2 = 0x400410u;
    k.t3 = 0x400418u;
    k.base = 0x400018u;
    k.clear = (int)image[0x400401u];
    k.grant = (int)image[0x400400u];
    sis_killslot(slot, image, &k);
    (void)get16;
}

static void run_28608(void)
{
    uint8_t *slot = image + 0x400018u;
    int32_t delta = (int32_t)(((uint32_t)image[0x400400u] << 24) |
                              ((uint32_t)image[0x400401u] << 16) |
                              ((uint32_t)image[0x400402u] << 8) |
                              (uint32_t)image[0x400403u]);

    sis_accum(slot, image, 0x40039Cu, delta);
}

int main(int argc, char **argv)
{
    static uint8_t rec[WORK_SIZE];
    static uint8_t out[WORK_SIZE];
    FILE *fin;
    FILE *fout;
    long n = 0;

    if (argc != 4) {
        printf("usage: dump_oracle <routine> <inputs> <outputs>\n");
        return 1;
    }
    image = calloc(IMG_SIZE, 1);
    if (!image) {
        printf("oom\n");
        return 1;
    }
    fin = fopen(argv[2], "rb");
    fout = fopen(argv[3], "wb");
    if (!fin || !fout) {
        if (fin)
            (void)fclose(fin);
        if (fout)
            (void)fclose(fout);
        printf("no records\n");
        return 1;
    }
    for (;; n++) {
        if (fread(rec, 1, WORK_SIZE, fin) != WORK_SIZE)
            break;
        memcpy(image + WORK_BASE, rec, WORK_SIZE);
        if (strcmp(argv[1], "15bd0") == 0)
            run_15bd0();
        else if (strcmp(argv[1], "28608") == 0)
            run_28608();
        else {
            printf("unknown routine: %s\n", argv[1]);
            (void)fclose(fin);
            (void)fclose(fout);
            return 1;
        }
        memcpy(out, image + WORK_BASE, WORK_SIZE);
        (void)fwrite(out, 1, WORK_SIZE, fout);
    }
    (void)fclose(fin);
    (void)fclose(fout);
    printf("cases: %ld\n", n);
    return 0;
}
