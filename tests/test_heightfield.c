/* The height field on the host: the arithmetic, and the cache check.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * TWO ROUTINES, AND THE SECOND NOW CALLS THE FIRST FOR REAL. When only
 * $1BAB2 was ported, $1BB50 was a stub here and the cases planted a
 * tile pair through it to steer the comparison. Both are ours now and
 * live in one file, so that stub is gone and a case has to move the
 * tile the way the game does: by moving the point. The test got more
 * faithful for it, and the planting it replaced could not have caught a
 * wrong shift.
 *
 * WHAT THIS COVERS THAT THE BOARD ORACLE CANNOT. The oracle plants
 * calls from the ROM's own snapshot and compares every write, which
 * settles whatever the game happened to do at that frame and says
 * nothing about coverage. Here the inputs are chosen:
 *
 *   - NEGATIVE COORDINATES, which decide signed against unsigned. The
 *     shift is `asr` and nothing in attract appears to go left of the
 *     origin, so a logical shift would pass every board row.
 *   - BOTH SIDES OF THE SLOPE DIAGONAL, including the equal case the
 *     ROM's `bge` puts on the 1 side.
 *   - THE TILE COMPARISON not moving, moving in x alone, in y alone,
 *     and the $FFFF sentinel sis_setup relies on.
 *
 * $1CABA stays a stub: what the rebuild does is the rebuild's business,
 * and this routine's business is calling it exactly when the tile moved.
 */

#include <stdint.h>
#include <stdio.h>

#include "heightfield.h"
#include "records.h"
#include "romcall.h"

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("test_heightfield: FAIL: %s\n", what);
        failures++;
    }
}

static int n_1caba;

void sis_rom_1caba(void)
{
    n_1caba++;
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

static void reset(void)
{
    head = blank;
    n_1caba = 0;
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_norm = 0;
    sis_sub_x = 0;
    sis_sub_y = 0;
    sis_slope = 0;
    sis_tile_x = 0;
    sis_tile_y = 0;
}

/* Run the quantize over one point and report the five cells. */
static void quant(int16_t x, int16_t y)
{
    reset();
    sis_pub_x = x;
    sis_pub_y = y;
    sis_quantize();
}

int main(void)
{
    /* ---- $1BB50, the quantize ---- */

    /* A: an ordinary point. 0x29 is tile 5 plus 1, 0x13 is tile 2 plus
     * 3, and 3 >= 1 puts it on the 1 side of the diagonal. */
    quant(0x29, 0x13);
    check(sis_sub_x == 1, "A sub_x is the low three bits");
    check(sis_sub_y == 3, "A sub_y is the low three bits");
    check(sis_tile_x == 5, "A tile_x is the point shifted right 3");
    check(sis_tile_y == 2, "A tile_y is the point shifted right 3");
    check(sis_slope == 1, "A slope is 1 when sub_y is above sub_x");

    /* B: the other side of the diagonal. */
    quant(0x07, 0x00);
    check(sis_sub_x == 7 && sis_sub_y == 0, "B the sub pair");
    check(sis_slope == 0, "B slope is 0 when sub_y is below sub_x");

    /* C: EQUAL IS THE 1 SIDE, which is what `bge` at $1BBA0 says. NAME
     * THE EDIT: write the comparison as `>` and this is the only case
     * that moves. */
    quant(0x0A, 0x12);
    check(sis_sub_x == 2 && sis_sub_y == 2, "C the sub pair is equal");
    check(sis_slope == 1, "C slope is 1 when the sub pair is equal");

    /* D: ONE PIXEL LEFT OF AND ABOVE THE ORIGIN. -1 >> 3 is -1 under an
     * arithmetic shift, stored as $FFFF; a logical shift would make it
     * 8191. -1 & 7 is 7, the far side of tile -1, which is the whole
     * reason the mask and the shift disagree about sign.
     *
     * NAME THE EDIT: make sis_pub_x unsigned, or the shift logical, and
     * only this case and E fail. */
    quant(-1, -8);
    check(sis_sub_x == 7, "D sub_x of -1 is 7");
    check(sis_sub_y == 0, "D sub_y of -8 is 0");
    check(sis_tile_x == 0xFFFF, "D tile_x of -1 is -1, not 8191");
    check(sis_tile_y == 0xFFFF, "D tile_y of -8 is -1");

    /* E: further out, where the shift rounds toward minus infinity. -9
     * is tile -2 plus 7, not tile -1 plus -1. */
    quant(-9, -9);
    check(sis_tile_x == 0xFFFE, "E tile_x of -9 is -2");
    check(sis_sub_x == 7, "E sub_x of -9 is 7");
    check(sis_slope == 1, "E an equal sub pair is still the 1 side");

    /* ---- $1BAB2, over the real quantize ---- */

    /* F: THE TILE DID NOT MOVE, so no rebuild. The record sits at tile
     * (5, 2) and the cells already say (5, 2). This is the case the
     * routine exists for and the one a board probe is most likely to
     * land on. */
    reset();
    head.pos_x.w.whole = 0x29;
    head.pos_y.w.whole = 0x13;
    head.ground.w.whole = 0x0789;
    sis_tile_x = 5;
    sis_tile_y = 2;
    sis_query_point(&head);
    check(n_1caba == 0, "F an unmoved tile does not rebuild");
    check(sis_pub_x == 0x29 && sis_pub_y == 0x13,
          "F the point was published");
    check(sis_norm == 0x0789, "F the reference height was published");
    check(sis_sub_x == 1 && sis_sub_y == 3 && sis_slope == 1,
          "F the quantize ran through the composition");

    /* G: x alone moved, reaching the rebuild through $1BAEA's `bne`. */
    reset();
    head.pos_x.w.whole = 0x29;
    head.pos_y.w.whole = 0x13;
    sis_tile_x = 4;
    sis_tile_y = 2;
    sis_query_point(&head);
    check(n_1caba == 1, "G a moved x rebuilds");

    /* H: y alone moved, reaching it through the SECOND comparison at
     * $1BAF4. NAME THE EDIT: drop that comparison and F, G and I all
     * still pass. */
    reset();
    head.pos_x.w.whole = 0x29;
    head.pos_y.w.whole = 0x13;
    sis_tile_x = 5;
    sis_tile_y = 9;
    sis_query_point(&head);
    check(n_1caba == 1, "H a moved y rebuilds");

    /* I: THE SENTINEL. $259B4 writes $FFFF to both cells before calling
     * this, and the point it then publishes is a real one, so the
     * comparison differs and the rebuild is forced. That is the
     * mechanism sis_setup depends on.
     *
     * AND THE SENTINEL IS NOT UNIVERSAL, which this case also records:
     * $FFFF is tile -1, and D above shows a point at -1 quantizes to
     * exactly that. A record left of the origin in both axes would
     * match the sentinel and skip the rebuild. The start positions are
     * well inside the board, so it does not arise; it is not the
     * impossibility the first note in setup.c claimed. */
    reset();
    head.pos_x.w.whole = 0x29;
    head.pos_y.w.whole = 0x13;
    sis_tile_x = 0xFFFF;
    sis_tile_y = 0xFFFF;
    sis_query_point(&head);
    check(n_1caba == 1, "I the $FFFF sentinel forces a rebuild");

    /* J: and the case that proves I is about the sentinel rather than
     * about $FFFF being special: a record AT tile -1 with the sentinel
     * set does not rebuild. */
    reset();
    head.pos_x.w.whole = -1;
    head.pos_y.w.whole = -1;
    sis_tile_x = 0xFFFF;
    sis_tile_y = 0xFFFF;
    sis_query_point(&head);
    check(n_1caba == 0, "J a point at tile -1 matches the sentinel");

    if (failures != 0) {
        printf("test_heightfield: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_heightfield: ok\n");
    return 0;
}
