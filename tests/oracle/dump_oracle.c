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

#include "membus.h"   /* sis_host_image, the base SIS_AT adds */
#include "memmap.h"   /* sis_olist, sis_idmap and the award tables */
#include "olist.h"    /* SIS_OLIST_NSLOTS */
#include "extents.h"  /* SIS_OLIST_STRIDE, off sis_extent_head */
#include "records.h"  /* struct sis_marble_rec, the $4009A4 record */
#include "slots.h"
#include "respawn.h"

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
    /* $4009A4 IS A MARBLE RECORD, which is what sis_killslot's first
     * argument became a head for: this staged it as a
     * struct sis_player_rec and only +$18 and +$19 are touched, so
     * the cast was harmless and still wrong. */
    struct sis_marble_rec *slot =
        (struct sis_marble_rec *)(image + 0x4009A4u);

    /* THE CONTEXT IS GONE: `k.cnt = 0x400396` and `k.base = 0x400018`
     * stood here and sis_killslot reaches both itself, which is what
     * $15BD0 does - they are its own instruction literals. The staging
     * below stays because it feeds the CALLEES, sis_unqueue and
     * sis_award, not this routine. */
    /* THE INTERFACE SEAM IS CLOSED, and this stages what closing it
     * costs. gen_oracle.py's header describes `t2` and `t3` as a seam:
     * the C port read RAM tables at $400410/$400418 where the TS reads
     * the live ROM, so the generator pinned t2[3] and t3[3] to the real
     * $23CD4/$23CF6 values. sis_award now reads those ROM addresses
     * directly, which is the seam gone - both sides read the same two
     * cells - but this replayer builds its image from the 8 KB record
     * and nothing else, so the ROM bytes have to be planted.
     *
     * INDEX 3 ONLY, because that is the only index $15BD0 passes:
     * $15C1A pushes `pea $0003`. Both values read off the running ROM
     * at $23CDA and $23D02, and they are the same two the host fixtures
     * assert. This is the "ROM-derived seam constants are baked into
     * the staging spec with their ROM addresses" the file header
     * already promises. */
    /* THE ENTRY TABLE AT ITS REAL ADDRESS, for the same reason: $18F70
     * is `movea.l #$0001F0E2,a0`, so sis_unqueue reads sis_idmap rather
     * than the $400440 RAM replica gen_oracle.py stages.
     *
     * SPELLED AS THE ARRAY IT IS. gen_oracle.py writes these as
     * `$4001DC + k * 0x0E` and calls the stride verified, but a $0E
     * stride is a TYPE - Atari's ROM came from C - and the type
     * already existed: struct sis_extent_head, 31 of them at the
     * sis_olist cell, which src/display.c has been casting
     * idmap-resolved records to all along. Written through its sizeof
     * so the stride cannot drift from the record. */
    {
        unsigned int e;

        for (e = 0; e < SIS_OLIST_NSLOTS; e++) {
            uint32_t v = SIS_OLIST_ADDR + e * SIS_OLIST_STRIDE;
            uint32_t at = SIS_IDMAP_ADDR + e * 4u;

            image[at] = (uint8_t)(v >> 24);
            image[at + 1u] = (uint8_t)(v >> 16);
            image[at + 2u] = (uint8_t)(v >> 8);
            image[at + 3u] = (uint8_t)v;
        }
    }
    image[0x23CD4u + 3u * 2u] = 0x03;
    image[0x23CD4u + 3u * 2u + 1u] = 0xE8;
    image[0x23CF6u + 3u * 4u] = 0x00;
    image[0x23CF6u + 3u * 4u + 1u] = 0x02;
    image[0x23CF6u + 3u * 4u + 2u] = 0x23;
    image[0x23CF6u + 3u * 4u + 3u] = 0xAA;
    /* The two modes are arguments now, so the staged bytes go straight
     * to the call rather than through the context. */
    sis_killslot(&slot->h, (int)image[0x400401u],
                 (int)image[0x400400u]);
    (void)get16;
}

static void run_28608(void)
{
    struct sis_player_rec *slot =
        (struct sis_player_rec *)(image + 0x400018u);
    int32_t delta = (int32_t)(((uint32_t)image[0x400400u] << 24) |
                              ((uint32_t)image[0x400401u] << 16) |
                              ((uint32_t)image[0x400402u] << 8) |
                              (uint32_t)image[0x400403u]);

    sis_accum(slot, delta, 0x40039Cu);
}

static void run_262b2(void)
{
    struct sis_respawn t;

    memset(&t, 0, sizeof t);
    t.state = 0x400394u;
    /* RAM dispatch copy staged by the generator from the
     * live ROM tables; the TS reads the ROM directly. */
    t.tab1e = 0x400A50u;
    t.g462 = 0x400462u;
    t.g466 = 0x400466u;
    t.g472 = 0x400472u;
    t.nslots = 0x400396u;
    t.base0 = 0x400018u;
    t.idx = 0x40046Au;
    t.r2b = 0x4009A4u;
    t.r3b = 0x401302u;
    sis_rfind(image, 0x400018u, &t);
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
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = image;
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
        else if (strcmp(argv[1], "262b2") == 0)
            run_262b2();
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
