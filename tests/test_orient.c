/* $1C61E on the host: the square root, at the edges the board agrees on.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY A HOST TEST WHEN THERE IS A BOARD ROW. The differential compares
 * sixty calls the game makes, and the game makes all sixty from one
 * narrow band: both call sites feed 1 + (min/max)^2, so the argument
 * never leaves [$4000, $8000] and the index never leaves 4 through 20.
 * That band is where the answer matters and the row is the authority on
 * it. What it cannot reach is the arithmetic's SHAPE at the ends, and
 * three of the four things that are easy to port wrong here show up
 * only there.
 *
 * EVERY EXPECTATION IS AN INDEPENDENT NUMBER. The table is
 * round(sqrt((i + 12) / 16) * $4000) and the vectors below are written
 * from that formula and from the ROM's own stated arithmetic, not from
 * running this port and recording what came out. Three of them were also
 * measured on the board with the call planted by hand, and those say so.
 *
 * FIVE BREAKS, EACH WATCHED, and what each one killed:
 *   - the index shift made arithmetic: group D, as a UBSan abort on
 *     "index -40 out of bounds" rather than a wrong value, which is the
 *     right failure and not a lesser one
 *   - the fraction mask widened to $7FF: B5, C3 and two of D1's four
 *   - the blend shifted by 8 instead of 10: six, across B, C and E
 *   - a dirty high half in the return: every value vector, and E2
 *   - the word arithmetic widened to long: NOTHING, and this is the
 *     one to read. orient.c says the delta is a `sub.w` and the bias an
 *     `add.w`, both of which wrap, and that is true of the ROM and
 *     unobservable from any argument this port accepts: the table's
 *     largest delta is 579 and its largest sum 24576, so sixteen bits
 *     cannot overflow. The comment describes the instruction; no check
 *     here covers it, and saying so is cheaper than a vector that
 *     cannot exist.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "orient.h"
#include "recmap.h"   /* sis_level, which the tilt branch turns on */
#include "romdata.h"

static int fails;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

static void eq(int32_t got, int32_t want, const char *what)
{
    if (got != want) {
        printf("FAIL %s: got %ld, want %ld\n", what, (long)got, (long)want);
        fails++;
    }
}

/* THE TABLE ITSELF, checked where the formula's three named constants
 * land on a value somebody can read off: unity, root two, and the top.
 * romdata.py already compares all 25 entries against the cartridge, so
 * this is not that check again - it is the three entries the comments
 * in orient.c and romdata.py cite by value, so that a reader who
 * believes those comments is believing something the build tests. */
static void group_a_table(void)
{
    eq(sis_sqrttab[4], 0x4000, "A entry 4 is unity");
    eq(sis_sqrttab[20], 0x5A82, "A entry 20 is root two");
    eq(sis_sqrttab[24], 0x6000, "A entry 24 is exactly 1.5");
    eq(sis_sqrttab[0], 0x376D, "A entry 0 is the bottom of the domain");
}

static void group_b_exact_entries(void)
{
    /* B1 and B2: A ZERO FRACTION RETURNS THE ENTRY UNCHANGED, which is
     * what pins the index arithmetic on its own, with the blend out of
     * the way. $4000 is (16 - 12) = entry 4 and $7000 is entry 16. An
     * index biased by anything but twelve misses both. */
    eq(sis_sqrt(0x4000), 0x4000, "B1 $4000 is entry 4 exactly");
    eq(sis_sqrt(0x7000), sis_sqrttab[16], "B2 $7000 is entry 16 exactly");

    /* B3: THE BOTTOM OF THE DOMAIN, the other end of the same check. */
    eq(sis_sqrt(0x3000), 0x376D, "B3 $3000 is entry 0 exactly");

    /* B5: THE TOP OF THE DOMAIN IS $8FFF, AND THERE IS NO $9000 VECTOR
     * HERE ON PURPOSE. Twenty-five entries make twenty-four intervals,
     * so $8FFF selects entry 23 and blends toward entry 24 - the last
     * endpoint - while $9000 would select entry 24 and read past the
     * array. UBSan caught exactly that when this group had a $9000
     * vector in it, which is how the bound got written down rather than
     * assumed. The answer mirrors C2: a fraction of $3FF over a delta
     * of 344 adds 343, one short of 24576. */
    eq(sis_sqrt(0x8FFF), 24575, "B5 $8FFF is one short of the top entry");

    /* B4: MEASURED ON THE BOARD. Entry 20 with a zero fraction, which
     * is also where B5 below starts from. */
    eq(sis_sqrt(0x8000), 0x5A82, "B4 $8000 is root two, measured");
}

static void group_c_the_blend(void)
{
    /* C1: MEASURED ON THE BOARD, and the one vector here that exercises
     * every part of the arithmetic at once. $6200 is entry 12 with a
     * fraction of $200: entries 12 and 13 are 20066 and 20480, so the
     * delta is 414 and the blend is 512 * 414 >> 10, which is 207.
     * The board returned $4F31, and 20066 + 207 is $4F31. */
    eq(sis_sqrt(0x6200), 20273, "C1 the blend, measured on the board");

    /* C2: THE SHIFT IS TEN AND NOT EIGHT OR TWELVE. A fraction of $3FF
     * is all but one step of the way to the next entry, so the answer
     * must land one short of it: 20066 + (1023 * 414 >> 10) = 20066 +
     * 413 = 20479, which is entry 13 less one. A shift of 8 overshoots
     * by a factor of four and a shift of 12 lands a quarter of the way
     * along. */
    eq(sis_sqrt(0x63FF), 20479, "C2 a full fraction stops one short");

    /* C3: THE FRACTION IS TEN BITS, not nine and not eleven. $6400 is
     * entry 13 with a zero fraction; if the mask were $7FF the low bit
     * of the index would leak in as a fraction of $400 instead. */
    eq(sis_sqrt(0x6400), 20480, "C3 the mask is ten bits");

    /* C4: THE BLEND TRUNCATES TOWARD ZERO ON A POSITIVE DELTA, which an
     * asr does because the value is positive here. A fraction of 1 over
     * a delta of 414 is 414 >> 10, which is 0, so the answer is the
     * entry itself and not one above it.
     *
     * $6001 AND NOT $6201: the fraction is the low TEN bits, so $6201
     * carries a fraction of $201 and tests nothing of the sort. */
    eq(sis_sqrt(0x6001), 20066, "C4 a fraction of one rounds down to nothing");
}

static void group_d_the_logical_shift(void)
{
    /* D1: THE SHIFT PICKING THE INDEX IS LOGICAL, which is the whole of
     * this group and cannot be seen anywhere in the game's own band.
     * $8000 has its top bit set: read as unsigned it is 32 and picks
     * entry 20, and B4 above has the board's agreement on that answer.
     * Read with an arithmetic shift it would be -32 and pick entry -44.
     *
     * The assertion here is not the value - B4 already made it - but
     * that EVERY argument with the top bit set stays in the table. An
     * arithmetic shift makes all four of these index far below it. */
    eq(sis_sqrt(0x8000), sis_sqrttab[20], "D1 $8000 picks entry 20");
    eq(sis_sqrt(0x8400), sis_sqrttab[21], "D1 $8400 picks entry 21");
    eq(sis_sqrt(0x8800), sis_sqrttab[22], "D1 $8800 picks entry 22");
    eq(sis_sqrt(0x8C00), sis_sqrttab[23], "D1 $8C00 picks entry 23");
}

static void group_e_the_high_half(void)
{
    /* E1: THE ARGUMENT'S HIGH WORD IS NOT READ. $1C622 takes a word out
     * of a pushed long, so anything above bit 15 is the caller's
     * business. A port that took the whole long would index on $12 here
     * rather than on $18 and leave the table entirely. */
    eq(sis_sqrt(0x00126200), 20273, "E1 the high word is ignored");
    eq(sis_sqrt((int32_t)0xFFFF6200), 20273, "E1 even when it is all ones");

    /* E2: THE ANSWER FILLS THE WHOLE RETURN, which is what the `ext.l`
     * at $1C66E does and what the differential compares. Every answer
     * in the domain is positive, so this says the high half is CLEAR
     * rather than that it is a sign - and a port returning a short with
     * a dirty high half fails here while agreeing on every value. */
    check((sis_sqrt(0x6200) & ~0xFFFFL) == 0, "E2 the high half is clear");
    check((sis_sqrt(0x3000) & ~0xFFFFL) == 0, "E2 at the bottom too");
}

/* ===================================================================
 * $1C014. Everything above is its private square root; what follows is
 * the routine itself, on the paths tests/test_setup.c cannot see.
 *
 * WHY HERE AND NOT THERE. Group A of that file runs $1C014 for real as
 * one step of a slot's setup, which reaches the projection, the sort and
 * the clamps. It cannot reach anything else, because a slot is set up
 * STOPPED and on level 1: no turn happens, the cursor does not move, and
 * every projected pair happens to ascend. The turn, the tilt and the
 * descending arm are driven directly from here.
 * =================================================================== */

static struct sis_player_rec rec;

/* Put the record in the state $259B4 leaves it in, minus the rose. */
static void stage(uint16_t level)
{
    memset(&rec, 0, sizeof rec);
    sis_level = level;
    rec.status = 1;
    rec.mode = 0;
    rec.cls = 0;
}

static void group_f_the_descending_arm(void)
{
    int i;

    /* THE EIGHT POINTS ARE CHOSEN, not seeded, so that every sorted pair
     * DESCENDS. That is the arm group A misses entirely: its pairs all
     * rise, so the $8000 bit, the backed-off column and the rise added
     * to the row are untested there and a port could drop all three.
     *
     * The rose is set with x and z zero and y stepping by 2048, which
     * makes the projection easy to follow by hand. With the record at
     * column 0 and row 0, so the row bias of seven is the whole of it:
     *   col = ((0 * 2) + ((y - 0) >> 10)) >> 1 = (y >> 10) >> 1
     *   row = ((7 * 2) + ((0 - (y >> 1)) >> 10)) >> 1
     * which for y = 0, 2048, ... 14336 gives the points
     *   (0,7) (1,6) (2,6) (3,5) (4,5) (5,4) (6,4) (7,3)
     * already in column order, so the sort has nothing to do and the
     * pairs are consecutive.
     *
     * Each pair is then run 1, rise -1: sis_oritab[1][1] is 17, the sign
     * bit makes it $8011, the column backs off by `run - 6` = -5 and the
     * row takes the rise and then sis_oribias[1] = -5. */
    stage(0);
    for (i = 0; i < 8; i++) {
        rec.rose[0][i] = 0;
        rec.rose[1][i] = (int16_t)(i * 2048);
        rec.rose[2][i] = 0;
    }

    sis_orient(&rec);

    eq(rec.ori[0].code, (int16_t)0x8011u, "F1 the first pair descends");
    eq(rec.ori[0].x, -5, "F1 and its column backed off");
    eq(rec.ori[0].y, 1, "F1 and its row took the rise and the bias");
    eq(rec.ori[1].code, (int16_t)0x8011u, "F2 the second pair descends");
    eq(rec.ori[1].x, -3, "F2 and its column backed off");
    eq(rec.ori[1].y, 0, "F2 and its row took the rise and the bias");
    eq(rec.ori[2].x, -1, "F3 the third pair's column");
    eq(rec.ori[2].y, -1, "F3 the third pair's row");
    eq(rec.ori[3].x, 1, "F4 the fourth pair's column");
    eq(rec.ori[3].y, -2, "F4 the fourth pair's row");

    /* F5: A STOPPED MARBLE DOES NOT STEP THE CURSOR. $1C092 branches
     * past the increment as well as past the turn, which is easy to miss
     * when the increment is written at the bottom of the turning code. */
    check(rec.rose_phase == 0, "F5 a stopped marble leaves the cursor");

    /* F6: AND DOES NOT TOUCH THE ROSE EITHER. The y values are still the
     * ones set above, so nothing rotated them and nothing rebuilt the
     * six derived directions from the first two. */
    eq(rec.rose[1][3], 3 * 2048, "F6 the rose is as it was left");
    eq(rec.rose[1][7], 7 * 2048, "F6 including the derived entries");
}

static void group_g_the_turn(void)
{
    /* A MARBLE MOVING ALONG ONE AXIS, which takes the branch at $1C0A4:
     * one magnitude is zero, so there is nothing to interpolate and the
     * direction is a unit vector. Every number below was worked out from
     * the instructions and the two tables, not read back off the port.
     *
     * vel_x is $1C00, so `asr.l #4` leaves 448 and vel_y leaves 0. The
     * direction is therefore ($4000, 0) NEGATED - $1C0C0 negates the x
     * half when ax is NOT negative - and the magnitude is 448.
     *
     * The angle is 448 / 7 = 64, which is one whole table step:
     *   c = sis_sine[1] = 16382, the fraction being zero
     *   s = sis_trig($1922 - 64 = 6370), index 99 and fraction 34, so
     *       392 + ((34 * (136 - 392)) >> 6) = 392 - 136 = 256
     *
     * With dx = -16384 and dy = 0 the matrix is
     *   m00 = ((16382 * 16384) >> 14) = 16382   m01 = 0   m02 = 256
     *   m11 = 16384   m12 = 0   m20 = -256   m21 = 0   m22 = 16382
     *
     * The seed's first direction is (4096, 4096, 0), so
     *   nx = (16382 * 4096) >> 14 = 4095, the half bit falling off
     *   ny = (16384 * 4096) >> 14 = 4096
     *   nz = (-256 * 4096) >> 14 = -64
     * and its squared length is 33,550,337, which is inside the window
     * $2000000 +/- $80000, so the renormalize is SKIPPED even though the
     * cursor points at this direction. */
    stage(0);
    rec.rose[0][0] = 4096;
    rec.rose[1][0] = 4096;
    rec.rose[2][0] = 0;
    rec.rose[0][1] = 4096;
    rec.rose[1][1] = -4096;
    rec.rose[2][1] = 0;
    rec.vel_x.all = 448u << 4;
    rec.vel_y.all = 0;

    sis_orient(&rec);

    eq(rec.rose[0][0], 4095, "G1 the turned x");
    eq(rec.rose[1][0], 4096, "G1 the turned y");
    eq(rec.rose[2][0], -64, "G1 the turned z, which was flat before");

    /* G2: THE SECOND BASIS DIRECTION GOES THROUGH THE SAME MATRIX but is
     * NOT a candidate for renormalizing, the cursor being 0. */
    eq(rec.rose[0][1], 4095, "G2 the second direction's x");
    eq(rec.rose[1][1], -4096, "G2 its y");
    eq(rec.rose[2][1], -64, "G2 and its z");

    /* G3: THE OTHER SIX ARE REBUILT, in the ROM's derivation order
     * rather than in compass order: negations first, then the sum, then
     * the two differences. A port that wrote them in the order the SEED
     * lists them would pass every length check and put the pattern's
     * segments in the wrong places. */
    eq(rec.rose[1][2], -4096, "G3 index 2 is the first negated");
    eq(rec.rose[1][3], 4096, "G3 index 3 is the second negated");
    eq(rec.rose[1][4], 0, "G3 index 4 is the sum");
    eq(rec.rose[1][5], 0, "G3 index 5 is the sum negated");
    eq(rec.rose[1][6], 8192, "G3 index 6 is the difference");
    eq(rec.rose[1][7], -8192, "G3 index 7 is it the other way");
    eq(rec.rose[2][4], -128, "G3 and the z axis is derived the same way");

    /* G4: THE CURSOR MOVED, once, because this marble did. */
    check(rec.rose_phase == 1, "G4 the cursor stepped");
}

static void group_h_the_tilt(void)
{
    /* LEVEL 5 TILTS A STOPPED MARBLE, which is the one branch that makes
     * sis_level worth reading at all: $1C08C sends a still marble
     * straight to the projection on every level but this one.
     *
     * $1C096 gives it a direction of ($10, $10) so there is an axis to
     * lean about, and the magnitude comes out of the same general path a
     * moving marble takes. The angle is then INVERTED, $600 less what it
     * would be, so a stopped marble gets the full lean. That sense is the
     * easy thing to get backwards and this group is the only place it
     * can fail. */
    stage(4);
    rec.rose[0][0] = 4096;
    rec.rose[1][0] = 4096;
    rec.rose[0][1] = 4096;
    rec.rose[1][1] = -4096;

    sis_orient(&rec);

    /* H1: THE EXACT LEAN, and it has to be exact or this group cannot
     * see the thing it exists for. `!= 0` was the first spelling and it
     * passed with the subtraction turned into an addition: both senses
     * tilt, they only tilt by slightly different amounts. The numbers
     * below are worked through the same way group G's are.
     *
     * $10 in both halves takes the GENERAL branch, both magnitudes being
     * nonzero and equal, so t is $4000, the root is sqrt($8000) = $5A82
     * and the direction is (-11585, 11585) - x negated, y not. The
     * magnitude is (16 * $5A82) >> 14 = 22 and the angle 22 / 7 = 3,
     * which $600 less is 1533: entry 23 with a fraction of 61.
     *   c = 15337 + ((61 * (15245 - 15337)) >> 6) = 15337 - 88 = 15249
     *   s = sis_trig(6434 - 1533 = 4901), entry 76 fraction 37, so
     *       6127 + ((37 * (5889 - 6127)) >> 6) = 6127 - 138 = 5989
     * The matrix then has m00 = m11 = 15814, m01 = -568 and
     * m20 = m21 = -4234, which turns (4096, 4096, 0) into
     * (3811, 3811, -2117). Its squared length is 33,529,131, inside the
     * window, so the renormalize is skipped here as well.
     *
     * TURNING THE $600 SUBTRACTION INTO AN ADDITION gives 1539 instead,
     * which lands on entry 24 and comes out at -2125. Eight units, and
     * nothing but an exact expectation catches it. */
    eq(rec.rose[0][0], 3811, "H1 a still marble on level 5 leans: x");
    eq(rec.rose[1][0], 3811, "H1 and y");
    eq(rec.rose[2][0], -2117, "H1 and z, which was flat before");
    check(rec.rose_phase == 1, "H1 and its cursor stepped");

    stage(3);
    rec.rose[0][0] = 4096;
    rec.rose[1][0] = 4096;
    rec.rose[0][1] = 4096;
    rec.rose[1][1] = -4096;

    sis_orient(&rec);

    /* H2: AND NOT ON THE LEVEL BEFORE IT. The comparison is against 4
     * exactly, not a range, so 3 has to behave like 0. */
    eq(rec.rose[2][0], 0, "H2 but not one level earlier");
    check(rec.rose_phase == 0, "H2 and the cursor stays put there");
}

static void group_i_the_renormalize(void)
{
    /* THE ONE BRANCH THE OTHER GROUPS ALL MISS, and they miss it for the
     * same reason: a rotation barely changes a vector's length, so every
     * direction in F, G and H comes out inside the window and the
     * rebuild never fires. Reaching it takes a rose that is ALREADY off
     * length, which is what this group hands it.
     *
     * The marble turns as in group G, so the matrix is the same, but the
     * first direction starts at (4472, 4472, 0) instead of
     * (4096, 4096, 0). Through that matrix it becomes
     * (4471, 4472, -70), whose squared length is 39,993,525 - well above
     * $2000000 + $80000, so $1C39C is entered.
     *
     * The scale is then sis_sqrt($2000000 / (39,993,525 >> 14)), which
     * is sis_sqrt(33,554,432 / 2441) = sis_sqrt(13746): entry 1 with a
     * fraction of 434, so 14768 + ((434 * (15326 - 14768)) >> 10) =
     * 14768 + 236 = 15004. Scaling by that gives (4094, 4095, -65),
     * whose squared length is 33,534,086 against the seed's 33,554,432 -
     * six hundredths of a percent, and that agreement is the check,
     * since nothing here was chosen to make it come out that way.
     *
     * ONLY THE CURSOR'S OWN DIRECTION IS REBUILT. The second one is left
     * off length deliberately so that I2 can say the rebuild did not
     * touch it: the cursor is 0, so direction 1 is turned and stored
     * without any length correction at all. */
    stage(0);
    rec.rose[0][0] = 4472;
    rec.rose[1][0] = 4472;
    rec.rose[2][0] = 0;
    rec.rose[0][1] = 4472;
    rec.rose[1][1] = -4472;
    rec.rose[2][1] = 0;
    rec.vel_x.all = 448u << 4;

    sis_orient(&rec);

    eq(rec.rose[0][0], 4094, "I1 the drifted direction was rebuilt: x");
    eq(rec.rose[1][0], 4095, "I1 and y");
    eq(rec.rose[2][0], -65, "I1 and z");

    /* I2: AND THE OTHER ONE WAS NOT, so it keeps the length it came in
     * with, turned but not corrected: (4471, -4472, -70). A port that
     * rebuilt every direction instead of the cursor's would pass I1 and
     * fail here, and would also do four times the arithmetic. */
    eq(rec.rose[0][1], 4471, "I2 the other direction is turned only: x");
    eq(rec.rose[1][1], -4472, "I2 and y");
    eq(rec.rose[2][1], -70, "I2 and z");
}

int main(void)
{
    group_a_table();
    group_b_exact_entries();
    group_c_the_blend();
    group_d_the_logical_shift();
    group_e_the_high_half();
    group_f_the_descending_arm();
    group_g_the_turn();
    group_h_the_tilt();
    group_i_the_renormalize();

    if (fails != 0) {
        printf("test_orient: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_orient: ok\n");
    return 0;
}
