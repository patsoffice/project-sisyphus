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

#include "orient.h"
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

int main(void)
{
    group_a_table();
    group_b_exact_entries();
    group_c_the_blend();
    group_d_the_logical_shift();
    group_e_the_high_half();

    if (fails != 0) {
        printf("test_orient: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_orient: ok\n");
    return 0;
}
