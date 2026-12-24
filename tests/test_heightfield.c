/* The height field on the host: the arithmetic, and the walk.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THIS IS THE ONLY CORRECTNESS INSTRUMENT $1CABA HAS. The effects
 * oracle cannot cover it: its whole output is sis_heightgrid, which
 * sits above the oracle's stack floor in a band the game's stack spills
 * through, so the window that was opened for it had to be closed again.
 * The board rows that remain cost it and say nothing about what it
 * computes. That raises what these cases have to carry.
 *
 * THE TABLES ARE ATARI'S, NOT STAGED. tools/romdata.py transcribes the
 * five from the cartridge, so the step triples, the screen offsets and
 * the corner bias here are the real ones. What a case stages is the
 * LEVEL: terrain words, links, reference heights and key bytes, which
 * are per-level data the walker reads rather than constants it carries.
 *
 * WHY THE CLASS TABLE IS FILLED UNIFORMLY in most cases. Working out
 * which entry a given tile lands on means redoing the row base, the
 * offset, the shift and the mask - that is the routine's own
 * arithmetic, and a test that recomputes it agrees with itself rather
 * than with the ROM. Filling every entry with one code reaches the arm
 * under test whatever the addressing does. Case R checks the addressing
 * instead as a PROPERTY - four corners reading four different places -
 * which no restatement of the formula can fake.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "heightfield.h"
#include "level.h"
#include "records.h"
#include "romdata.h"

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("test_heightfield: FAIL: %s\n", what);
        failures++;
    }
}

/* NOT NAMED `rec`: records.h's inline accessors all take a parameter of
 * that name, and a file-scope `rec` shadows every one of them. cppcheck
 * reports it ten times over, pointing at records.h rather than here. */
static struct sis_rec_head head;

/* ZERO WITHOUT A memset: static storage is zero-initialized, so this is
 * the blank record each case assigns from. At FILE scope, like the same
 * record in test_setup.c and old-ports/tests/test_setup.c; as a
 * function-local static cppcheck reads it as never assigned. */
static const struct sis_rec_head blank;

static struct sis_level_header lvl;

/* The terrain word table sis_tsearch_bounds[0] points at. The $7FE mask
 * halved bounds the index at 1023. */
#define CLASSES 1024
static uint16_t classes[CLASSES];

/* A host stand-in for the level's key table. keytab_ptr holds a ROM
 * ADDRESS, so this is the one input that comes through SIS_AT rather
 * than a typed global: it is a big-endian long in Atari's blob pointing
 * into Atari's blob, which no amount of typing changes. */
#define IMAGE_LEN 0x1000
#define KEYTAB_AT 0x100
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* The query's tile, chosen so every corner the walk visits is inside
 * both the level and the playfield:
 *
 *   row = tile_y + 1 + tile_x - $15 = 10,  col = $15 - tile_x + 5 = 16
 *
 * The walk visits rows 10, 10, 11, 9 and columns 16, 15, 15, 15. Rows
 * stay under the staged count, columns under the 22 the shift tables
 * hold, and a row base for pair 4 or 5 is under $300, well inside the
 * playfield's $2000. */
#define TILE_X 10
#define TILE_Y 20
#define STAGED_ROWS 24
#define REF_AT_ROW 0x100

/* The poison a rebuild overwrites. No height the staged level can
 * produce is this, so a cell still holding it was not written. */
#define POISON 0x5A5A

/* The height a flat or two-height word resolves to: the low seven bits
 * less the $40 bias, plus the row's reference. Spelled once because
 * writing it per case is how `3 - $40 + ref` got in - the field of
 * $F043 is $43, and $43 - $40 IS the 3, so subtracting the bias again
 * put every expectation 64 low. */
#define FLAT_H(code) ((int16_t)(((code) & 0x7F) - 0x40 + REF_AT_ROW))

static void stage(uint16_t code)
{
    int i;

    for (i = 0; i < CLASSES; i++)
        classes[i] = code;
    sis_tsearch_bounds[0] = classes;

    memset(image, 0, sizeof(image));
    sis_host_image = image;
    wr_be32(lvl.keytab_ptr, KEYTAB_AT);
    wr_be16(lvl.rows, STAGED_ROWS);
    sis_lvlrec = &lvl;

    for (i = 0; i < 160; i++)
        sis_refs[i] = REF_AT_ROW;
    memset(sis_rlinks, 0, SIS_RLINKS_LEN);
    memset(sis_playfield, 0, SIS_PLAYFIELD_LEN);
    for (i = 0; i < 16; i++)
        sis_heightgrid[i] = POISON;

    sis_tile_x = TILE_X;
    sis_tile_y = TILE_Y;
}

/* True when all four corners of one tile hold v. */
static int cell_is(int tile, int16_t v)
{
    int k;

    for (k = 0; k < 4; k++)
        if (sis_heightgrid[tile * 4 + k] != v)
            return 0;
    return 1;
}

int main(void)
{
    int i;

    /* ---- $1BB50, the quantize ---- */

    /* A: an ordinary point. 0x29 is tile 5 plus 1, 0x13 is tile 2 plus
     * 3, and 3 >= 1 puts it on the 1 side of the diagonal. */
    sis_pub_x = 0x29;
    sis_pub_y = 0x13;
    sis_quantize();
    check(sis_sub_x == 1 && sis_sub_y == 3, "A the sub pair");
    check(sis_tile_x == 5 && sis_tile_y == 2, "A the tile pair");
    check(sis_slope == 1, "A slope is 1 when sub_y is above sub_x");

    /* B: the other side of the diagonal. */
    sis_pub_x = 0x07;
    sis_pub_y = 0x00;
    sis_quantize();
    check(sis_slope == 0, "B slope is 0 when sub_y is below sub_x");

    /* C: EQUAL IS THE 1 SIDE, which is what `bge` at $1BBA0 says. NAME
     * THE EDIT: write the comparison as `>` and only this case moves. */
    sis_pub_x = 0x0A;
    sis_pub_y = 0x12;
    sis_quantize();
    check(sis_sub_x == 2 && sis_sub_y == 2, "C the sub pair is equal");
    check(sis_slope == 1, "C slope is 1 when the sub pair is equal");

    /* D: one pixel left of and above the origin. -1 >> 3 is -1 under an
     * arithmetic shift, stored $FFFF; a logical shift would make it
     * 8191. NAME THE EDIT: make the shift logical and D and E fail. */
    sis_pub_x = -1;
    sis_pub_y = -8;
    sis_quantize();
    check(sis_sub_x == 7 && sis_sub_y == 0, "D the sub pair of -1 and -8");
    check(sis_tile_x == 0xFFFF, "D tile_x of -1 is -1, not 8191");
    check(sis_tile_y == 0xFFFF, "D tile_y of -8 is -1");

    /* E: further out, where the shift rounds toward minus infinity. */
    sis_pub_x = -9;
    sis_pub_y = -9;
    sis_quantize();
    check(sis_tile_x == 0xFFFE, "E tile_x of -9 is -2");
    check(sis_sub_x == 7, "E sub_x of -9 is 7");

    /* ---- $1BAB2, and whether it reaches the rebuild ---- */

    /* THE DETECTOR IS THE REBUILD'S OWN EFFECT, not a counted stub.
     * $1CABA is ours now and lives in this file, so there is nothing
     * left to intercept. A staged row count of 0 puts every corner out
     * of bounds, so a rebuild that runs writes sixteen zeros over the
     * poison and one that does not leaves it. That tests the real
     * composition rather than a stand-in for it. */
    for (i = 0; i < 5; i++) {
        static const char *const what[] = {
            "F an unmoved tile does not rebuild",
            "G a moved x rebuilds",
            "H a moved y rebuilds",
            "I both axes moved rebuilds",
            "J the $FFFF sentinel forces a rebuild",
        };
        int moved_x = i == 1 || i == 3;
        int moved_y = i == 2 || i == 3;

        stage(0);
        wr_be16(lvl.rows, 0);
        head = blank;
        head.pos_x.w.whole = TILE_X * 8;
        head.pos_y.w.whole = TILE_Y * 8;
        if (i == 4) {
            sis_tile_x = 0xFFFF;
            sis_tile_y = 0xFFFF;
        } else {
            sis_tile_x = (uint16_t)(TILE_X - (moved_x ? 1 : 0));
            sis_tile_y = (uint16_t)(TILE_Y - (moved_y ? 1 : 0));
        }
        sis_query_point(&head);
        check((sis_heightgrid[0] == POISON) == (i == 0), what[i]);
    }

    /* ---- $1CABA, arm by arm ---- */

    /* K: EVERY CORNER OUT OF RANGE. A row count of 0 fails the bounds
     * check on all four, so the grid is zeroed whole. */
    stage(0xF040);
    wr_be16(lvl.rows, 0);
    sis_refill_grid();
    for (i = 0; i < 16; i++)
        check(sis_heightgrid[i] == 0, "K an out-of-range row zeroes");

    /* L: a terrain word of 0 is flat zero, inside the level. */
    stage(0);
    sis_refill_grid();
    for (i = 0; i < 16; i++)
        check(sis_heightgrid[i] == 0, "L a zero terrain word zeroes");

    /* M: THE FLAT ARM, $F000 and up. The low seven bits are a height
     * biased by $40 and all four corners take it. */
    stage(0xF043);
    sis_refill_grid();
    check(cell_is(0, FLAT_H(0xF043)), "M flat tile 0");
    check(cell_is(3, FLAT_H(0xF043)), "M flat tile 3");

    /* N: THE TWO-HEIGHT ARM. The top four bits pick, one per corner,
     * between the biased height and that height less the corner bias.
     * $9043 sets bits 12 and 15, so corners 0 and 3 take the biased
     * height and 1 and 2 take the other: a wrong bit order fails here.
     *
     * The bias itself is Atari's table, so the check is the PATTERN
     * rather than its value. */
    stage(0x9043);
    sis_refill_grid();
    check(sis_heightgrid[0] == sis_heightgrid[3],
          "N corners 0 and 3 take the same height");
    check(sis_heightgrid[1] == sis_heightgrid[2],
          "N corners 1 and 2 take the same height");
    check(sis_heightgrid[0] == FLAT_H(0x9043),
          "N the set bits take the biased height");
    check(sis_heightgrid[0] != sis_heightgrid[1],
          "N the clear bits take a different one");

    /* O: THE PROFILE ARM, under $800: four bytes out of the level's key
     * table, each biased by the reference less $80, and A ZERO BYTE
     * STAYS ZERO rather than becoming the bias. The third byte proves
     * that last part. */
    stage(0x40);
    image[KEYTAB_AT + 0x40] = 1;
    image[KEYTAB_AT + 0x41] = 2;
    image[KEYTAB_AT + 0x42] = 0;
    image[KEYTAB_AT + 0x43] = 4;
    sis_refill_grid();
    check(sis_heightgrid[0] == (int16_t)(1 + REF_AT_ROW - 0x80),
          "O the first profile byte");
    check(sis_heightgrid[1] == (int16_t)(2 + REF_AT_ROW - 0x80),
          "O the second profile byte");
    check(sis_heightgrid[2] == 0, "O a zero profile byte stays zero");
    check(sis_heightgrid[3] == (int16_t)(4 + REF_AT_ROW - 0x80),
          "O the fourth profile byte");

    /* P: THE LINK CHASE. A word in [$800,$1000) is an index back into
     * the link table, followed until it leaves that window. Two hops
     * here, so a chase that runs once reports the wrong height. */
    stage(0x800);
    sis_rlinks[0] = 0x802;
    sis_rlinks[1] = 0xF043;
    sis_refill_grid();
    check(cell_is(0, FLAT_H(0xF043)), "P a two-hop link resolves");

    /* Q: a link that resolves to zero still zeroes, which is the arm
     * order mattering: the chase runs before the zero test. */
    stage(0x800);
    sis_rlinks[0] = 0;
    sis_refill_grid();
    check(cell_is(0, 0), "Q a link to zero zeroes");

    /* R: THE WALK ACTUALLY MOVES. Every case above fills the class
     * table uniformly, so all four corners would agree even if the step
     * triples were ignored and one tile were read four times.
     *
     * TWO THINGS HAVE TO VARY FOR THIS TO SEE ANYTHING, and the first
     * draft only did one of them: the class table counted up, but the
     * playfield was still zeroed, so every corner extracted index 0 and
     * read the same entry however the walk stepped. The case passed
     * nothing and failed for the right reason. The playfield needs a
     * pattern too.
     *
     * The multiplier is arbitrary - any pattern varying faster than the
     * ten-bit stride does - but it is FIXED, so this is a repeatable
     * probe rather than a reroll until green. What the case asserts is
     * the property: four corners, four different terrain words.
     *
     * NAME THE EDIT: drop the `col` or the `row` step at the foot of
     * the loop, or take the wrong parity arm, and cells collapse onto
     * each other. This is the only case that can see it. */
    stage(0);
    for (i = 0; i < CLASSES; i++)
        classes[i] = (uint16_t)(0xF000u + (unsigned)i);
    for (i = 0; i < (int)(SIS_PLAYFIELD_LEN / 2); i++)
        sis_playfield[i] = (uint16_t)((unsigned)i * 0x9E37u);
    sis_refill_grid();
    check(sis_heightgrid[0] != sis_heightgrid[4] &&
              sis_heightgrid[0] != sis_heightgrid[8] &&
              sis_heightgrid[0] != sis_heightgrid[12] &&
              sis_heightgrid[4] != sis_heightgrid[8] &&
              sis_heightgrid[4] != sis_heightgrid[12] &&
              sis_heightgrid[8] != sis_heightgrid[12],
          "R the four corners read four different terrain words");

    if (failures != 0) {
        printf("test_heightfield: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_heightfield: ok\n");
    return 0;
}
