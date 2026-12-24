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
/* marble_program.bin's own size: a flat image of $0..$87FFF, which is
 * the BIOS, the cartridge and the banked window. test_machine sizes
 * its image the same way and for the same reason. */
#define PROGRAM_SIZE 0x88000u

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
    /* NOTHING IS PLANTED HERE ANY MORE, because main() loads the real
     * cartridge and the ROM these routines read is simply present.
     *
     * TWO STAND-INS STOOD HERE AND BOTH ARE GONE. The first wrote the
     * award delta and award long for index 3 - `$03E8` at $23CD4+6 and
     * `$000223AA` at $23CF6+12, "read off the running ROM", which is
     * exactly what the ROM now supplies. The second SYNTHESISED
     * sis_idmap's 31 pointers as `$4001DC + k * $0E`; checked against
     * the image, $1F0E2 really holds $4001DC, $4001EA, $4001F8,
     * $400206 and so on, so the loop was computing data the ROM
     * already had.
     *
     * That both stand-ins turned out to agree with the ROM byte for
     * byte is the good case. It is still better not to compute what
     * can be read. */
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
    /* THE CONTEXT IS GONE: sis_rfind reached eleven addresses through
     * it and reaches all eleven absolutely now - the level word, the
     * three result cells, the three swept arrays, the slot count, the
     * witness cell and the per-level table. Ten are RAM inside the
     * $400000..$401FFF record this replayer loads, so they stage
     * themselves.
     *
     * THE TABLE IS THE ONE THAT MOVED, and the relocation it used to
     * go through is worth recording. `t.tab1e` pointed at $400A50 -
     * inside the record - where the generator had packed a copy of
     * the ROM table AND its six lists contiguously. That copy is
     * genuine: its six pointers are $400A68, $400B58, $400C98,
     * $400DF8, $401078 and $40121C, whose gaps are $F0, $140, $160,
     * $280 and $1A4, exactly the gaps between the ROM's $1F1D8,
     * $1F2C8, $1F408, $1F568, $1F7E8 and $1F98C. Same data, rebased,
     * because the record is all this replayer carries.
     *
     * NOW THE ROUTINE READS $1EF1A, which the record cannot reach, so
     * main() loads the actual cartridge image under the record and
     * the real table is simply there. See the note on the load. */
    sis_rfind((const struct sis_player_rec *)(image + 0x400018u));
}

int main(int argc, char **argv)
{
    static uint8_t rec[WORK_SIZE];
    static uint8_t out[WORK_SIZE];
    FILE *fin;
    FILE *fout;
    long n = 0;

    if (argc != 5) {
        printf("usage: dump_oracle <routine> <inputs> <outputs> "
               "<program.bin>\n");
        return 1;
    }
    image = calloc(IMG_SIZE, 1);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = image;
    if (!image) {
        printf("oom\n");
        return 1;
    }
    /* THE ACTUAL CARTRIDGE, UNDER THE RECORD. marble_program.bin is a
     * flat image of the low address space indexed by Atari address -
     * $88000 of it, BIOS and cartridge and the banked window - so
     * loading it at offset 0 puts every ROM table a ported routine
     * reads exactly where the ROM puts it. Checked: offset $1EF1A in
     * the file is `00 01 f1 d8 00 01 f2 c8 ...`, the six respawn
     * pointers Ghidra reports.
     *
     * THIS REPLACES PLANTING SEAM CONSTANTS BY HAND. The award delta
     * and award long run_15bd0 used to write in, the idmap pointers
     * it used to synthesise, and the relocated respawn table the
     * record carried were each a stand-in for ROM this program did
     * not have. It has the ROM now, so they come from the ROM.
     *
     * The record is copied over $400000 afterwards and the two are
     * disjoint, so RAM staging still wins where it should. */
    {
        FILE *from = fopen(argv[4], "rb");
        size_t got;

        if (!from) {
            printf("no program image: %s\n", argv[4]);
            return 1;
        }
        got = fread(image, 1, PROGRAM_SIZE, from);
        (void)fclose(from);
        if (got != PROGRAM_SIZE) {
            printf("short program image: %zu of %u\n", got,
                   (unsigned int)PROGRAM_SIZE);
            return 1;
        }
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
