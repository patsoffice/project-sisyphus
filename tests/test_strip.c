/* $1AD54, on the host: the nine quadrant cases read one at a time.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THE BOARD ROW CANNOT DO HERE, and it is not an arm of the logic.
 * tests/phosphor/diff_1ad54.rhai covers the painter over 248 vectors on
 * both images, and it covers the arithmetic better than a host can,
 * because it reads the real level data through the real projection. Two
 * things are awkward there and direct here:
 *
 *   ONE CORNER AT A TIME. A 4x4 strip fires all nine quadrant cases in
 *   one call, which is what makes the board vectors sharp, but when one
 *   of them is wrong the comparison names a cell index rather than a
 *   case. Here each case is its own assertion with its own name, so a
 *   wrong corner says WHICH corner.
 *
 *   THE WINDING, STATED AS A RULE. The nine cases are not a product of
 *   two booleans: the row half of the corner index flips with the
 *   column, and the test below says that in the form a reader can check
 *   against the 3x3 table rather than against 528 group words.
 *
 * THE STREAM AND THE LEVEL RECORD ARE STAGED IN THE HOST IMAGE. On the
 * host SIS_AT(a) is sis_host_image + a, so a test that reaches a real
 * address has to own the image; without it ASan takes the first read of
 * $400474. */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "display_tiles.h"
#include "level.h"
#include "membus.h"
#include "memmap.h"
#include "recmap.h"
#include "slapstic.h"  /* sis_bank_read and sis_bank_write_at, both ports */
#include "tsearch.h"

#define IMAGE_LEN 0x402000

static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* Above the group block, which runs from SIS_DRIVEREC_ADDR for 528
 * groups: the board fixture had to move for the same reason. */
#define REC_ADDR 0x401C80u
#define LVL_ADDR 0x401D00u
#define TAB_ADDR 0x401D40u
#define STREAM_ADDR 0x401D80u

/* sis_terrain_build's OWN CALLEES, stubbed. The file holds both
 * routines and the linker wants both sets of symbols, but none of these
 * has anything to do with painting one strip: $2FFB8 - a port now,
 * so the stub carries its C name - arms a bank,
 * $1AA38 classifies a finished row,. sis_pf_rowbase is not stubbed: it is
 * generated data, so src/romdata.c brings the real table. A stub that is never called cannot
 * hide anything - sis_strip_paint reaches none of them, which is what
 * the whole-image clear in stage() would show if it did. */
void sis_bank_read(int32_t sel)
{
    (void)sel;
    assert(0 && "the strip painter does not arm a bank");
}

/* WAS sis_rom_2ff40 AND IS THE SAME ABORT. $2FF40 is a port now, so the
 * name changed and the claim did not: this file stubs both window
 * routines rather than linking src/slapstic.c, because what it asserts
 * is that the strip painter reaches NEITHER. */
void sis_bank_write_at(int32_t n)
{
    (void)n;
    assert(0 && "the strip painter does not switch a bank");
}

void sis_tclassify(int32_t flag, int32_t refs, struct sis_tilegroup *grp)
{
    (void)flag;
    (void)refs;
    (void)grp;
    assert(0 && "the strip painter does not classify");
}

/* The eight direction entries of sis_steps, read from $1ECEA. */
static const int8_t STEPS[8][2] = {
    { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 },
    { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 }
};

static struct sis_tilegroup *group(int32_t diag, int32_t srow)
{
    return &((struct sis_tilegroup *)(void *)SIS_AT(SIS_DRIVEREC_ADDR))
                [diag * SIS_TCLASS_GROUPS + srow];
}

/* Stage one strip and paint it. The record's six fields are written as
 * bytes, which is what they are: writing word 0 as 0x1307 would hide
 * the point that col0 is signed and row0 is not. */
static void stage(int8_t col0, uint8_t row0, int8_t cspan, uint8_t rspan,
                  int16_t base, int8_t top, uint8_t dir,
                  const uint8_t *stream, uint32_t n)
{
    uint32_t i;

    memset(image, 0, sizeof image);
    sis_host_image = image;

    SIS_AT(REC_ADDR)[0] = (uint8_t)col0;
    SIS_AT(REC_ADDR)[1] = row0;
    SIS_AT(REC_ADDR)[2] = (uint8_t)cspan;
    SIS_AT(REC_ADDR)[3] = rspan;
    at_put16(REC_ADDR + 4u, (uint16_t)base);
    SIS_AT(REC_ADDR)[6] = (uint8_t)top;
    SIS_AT(REC_ADDR)[7] = dir;

    /* THE STEP TABLE HAS TO BE STAGED, because the host image holds no
     * ROM at $1ECEA and an unstaged table reads as zeros - which is not
     * a wrong answer but a HANG, the walk stepping by zero and never
     * reaching its end. These are the genuine bytes at that address,
     * 00 01 00 01 / 00 01 FF FF / FF FF 00 01 / FF FF FF FF then
     * 00 01 00 01 / FF FF 00 01 / FF FF FF FF / 00 01 FF FF, and the
     * board differential is what checks the table itself: this only
     * needs the walk to move. */
    for (i = 0; i < 8; i++) {
        at_put16(SIS_STEPS_ADDR + (uint32_t)i * 4u,
                 (uint16_t)(int16_t)STEPS[i][0]);
        at_put16(SIS_STEPS_ADDR + (uint32_t)i * 4u + 2u,
                 (uint16_t)(int16_t)STEPS[i][1]);
    }

    /* sis_lvlrec IS A LINKED VARIABLE, not an image read: rom3.ld puts
     * it at $400474 on the board, and on the host it is a plain pointer
     * in build/memmap.c. Writing $400474 in the image leaves it null,
     * which UBSan reports as a member access through one. */
    sis_lvlrec = (struct sis_level_header *)(void *)SIS_AT(LVL_ADDR);
    at_put32(LVL_ADDR + 0x20u, TAB_ADDR);
    at_put32(TAB_ADDR, STREAM_ADDR);
    for (i = 0; i < n; i++) {
        SIS_AT(STREAM_ADDR)[i] = stream[i];
    }
    SIS_AT(STREAM_ADDR)[n] = 0x80u;
}

int main(void)
{
    const uint8_t one[1] = { 7 };

    /* ---- A: the nine quadrant cases, one corner at a time -------- */
    /* A 4x4 strip at (0,0) with a rowbase of 4 keeps every cell in the
     * window, and a stream of sixteen distinct bytes makes each cell's
     * sample identify the cell it came from. The walk is direction 0,
     * so rows outside and columns inside, and the sample for (col,row)
     * is the (row * 4 + col)th byte. */
    {
        uint8_t s[16];
        int i;

        for (i = 0; i < 16; i++) {
            s[i] = (uint8_t)(i + 1);
        }
        stage(0, 0, 4, 4, 0, 0, 0, s, 16);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 1);

        /* (0,0) is the first column AND the first row: corner 2 alone,
         * and the first sample. diag 0, srow 0 + 4 - 0 = 4. */
        assert(group(0, 4)->corner[2] == 1);
        assert(group(0, 4)->corner[0] == 0);
        assert(group(0, 4)->corner[1] == 0);
        assert(group(0, 4)->corner[3] == 0);

        /* (3,0) is the LAST column and the first row: corner 1 alone.
         * diag 3, srow 1 + 4 - 3 = 2, sample 4. */
        assert(group(3, 2)->corner[1] == 4);
        assert(group(3, 2)->corner[0] == 0);
        assert(group(3, 2)->corner[2] == 0);
        assert(group(3, 2)->corner[3] == 0);

        /* (0,3) is the first column and the LAST row: corner 3 alone.
         * diag 3, srow 1 + 4 - 0 = 5, sample 13. */
        assert(group(3, 5)->corner[3] == 13);
        assert(group(3, 5)->corner[0] == 0);
        assert(group(3, 5)->corner[1] == 0);
        assert(group(3, 5)->corner[2] == 0);

        /* (3,3) is last on both: corner 0 alone. diag 6, srow 3 + 4 - 3
         * = 4, sample 16. */
        assert(group(6, 4)->corner[0] == 16);
        assert(group(6, 4)->corner[1] == 0);
        assert(group(6, 4)->corner[2] == 0);
        assert(group(6, 4)->corner[3] == 0);

        /* (1,0): interior column, first row. Corners 1 and 2, which is
         * the pair a (col,row) reading gets right. diag 1, srow 0 + 4
         * - 1 = 3, sample 2. */
        assert(group(1, 3)->corner[1] == 2);
        assert(group(1, 3)->corner[2] == 2);
        assert(group(1, 3)->corner[0] == 0);
        assert(group(1, 3)->corner[3] == 0);

        /* (1,3): interior column, LAST row. Corners 0 and 3 - NOT 0 and
         * 1. This is where the winding shows: the row half of the index
         * has flipped relative to the case above. diag 4, srow 2 + 4 -
         * 1 = 5, sample 14. */
        assert(group(4, 5)->corner[0] == 14);
        assert(group(4, 5)->corner[3] == 14);
        assert(group(4, 5)->corner[1] == 0);
        assert(group(4, 5)->corner[2] == 0);

        /* (0,1): first column, interior row. Corners 2 and 3. diag 1,
         * srow 0 + 4 - 0 = 4, sample 5. */
        assert(group(1, 4)->corner[2] == 5);
        assert(group(1, 4)->corner[3] == 5);
        assert(group(1, 4)->corner[0] == 0);
        assert(group(1, 4)->corner[1] == 0);

        /* (3,1): LAST column, interior row. Corners 0 and 1. diag 4,
         * srow 2 + 4 - 3 = 3, sample 8. */
        assert(group(4, 3)->corner[0] == 8);
        assert(group(4, 3)->corner[1] == 8);
        assert(group(4, 3)->corner[2] == 0);
        assert(group(4, 3)->corner[3] == 0);

        /* (1,1): interior on both axes. All four. diag 2, srow 1 + 4 -
         * 1 = 4, sample 6. */
        assert(group(2, 4)->corner[0] == 6);
        assert(group(2, 4)->corner[1] == 6);
        assert(group(2, 4)->corner[2] == 6);
        assert(group(2, 4)->corner[3] == 6);
    }

    /* ---- B: the sample, the base and the negate bit -------------- */
    {
        stage(0, 0, 1, 1, 100, 0, 0, one, 1);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 1);
        assert(group(0, 4)->corner[2] == 107);

        /* Bit 3 of dir subtracts the sample from the base instead. */
        stage(0, 0, 1, 1, 100, 0, 8, one, 1);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 1);
        assert(group(0, 4)->corner[2] == 93);

        /* A NEGATIVE SAMPLE, which is the half the host reaches more
         * directly than the board: the stream is signed bytes and $80
         * is the terminator, so $FF is the most negative sample a
         * strip can carry. */
        {
            const uint8_t neg[1] = { 0xFF };

            stage(0, 0, 1, 1, 100, 0, 0, neg, 1);
            sis_strip_paint((const struct sis_strip_rec *)(const void *)
                                SIS_AT(REC_ADDR),
                            0, 4, 24, 1);
            assert(group(0, 4)->corner[2] == 99);
        }
    }

    /* ---- C: the visibility bit and the zero span ----------------- */
    {
        /* A clear visibility bit paints nothing. */
        stage(0, 0, 4, 4, 0, 0, 0, one, 1);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 0);
        assert(group(0, 4)->corner[2] == 0);

        /* ONLY ITS LOW WORD IS READ. $1AE24 is a `tst.w` on the low half
         * of the pushed long, so a visibility of $10000 is ZERO. No
         * board vector can stage that: the caller builds the argument
         * from one bit. */
        stage(0, 0, 4, 4, 0, 0, 0, one, 1);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 0x10000);
        assert(group(0, 4)->corner[2] == 0);

        /* And a span of zero paints nothing with the bit SET. */
        stage(0, 0, 0, 4, 0, 0, 0, one, 1);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 1);
        assert(group(0, 4)->corner[2] == 0);
    }

    /* ---- D: the stream wraps on its sentinel --------------------- */
    {
        /* Two samples then the sentinel, over a 4x1 strip: the third
         * cell takes the first sample again. Direction 0 walks columns
         * inside, so the four cells are (0,0) through (3,0). */
        const uint8_t two[2] = { 11, 22 };

        stage(0, 0, 4, 1, 0, 0, 0, two, 2);
        sis_strip_paint((const struct sis_strip_rec *)(const void *)
                            SIS_AT(REC_ADDR),
                        0, 4, 24, 1);
        /* (0,0) first and last row, first column: corner 2, sample 11.
         * (1,0) and (2,0) interior columns on a single-row strip are
         * first AND last row, so they take corner 2 as well. */
        assert(group(0, 4)->corner[2] == 11);
        assert(group(1, 3)->corner[1] == 22);
        assert(group(1, 3)->corner[2] == 22);
        assert(group(2, 3)->corner[1] == 11);
        assert(group(3, 2)->corner[1] == 22);
    }

    printf("test_strip: ok\n");
    return 0;
}
