/* Host groups for $18CD2, the attract marbles' spawn.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attract.h"
#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"
#include "romdata.h"

/* AN IMAGE THAT REACHES THE COLOR RAM, which this file did not need
 * until $26CFA became ours: the palette is at $B00000, so the buffer
 * has to span eleven megabytes to let SIS_AT reach the last bank. On
 * the heap rather than in BSS, as membus.h asks, so that ASan's
 * redzones still catch a bank index that runs off the end. */
#define IMAGE_LEN (SIS_PALETTE_ADDR + SIS_PALETTE_LEN)
static uint8_t *image;

/* THE RANDOM IS A SCRIPT, NOT A GENERATOR. The ROM's $13A98 is an LFSR
 * and what matters here is not which numbers come out but WHICH BOUND
 * EACH CALL ASKS FOR and in what order: the four position calls take
 * $100, $80, $60 and $60, and the kind call takes 8 or 2. A stub that
 * records the bounds and returns a value this file chooses turns both
 * halves into something a group can assert.
 *
 * Returning bound-1 by default also puts every field at the top of its
 * range, which is where an off-by-one in the shift or the bias shows. */
#define MAX_CALLS 64
static int32_t seen_bound[MAX_CALLS];
static int n_rand;
static int16_t forced[MAX_CALLS];
static int n_forced;

/* A PORT NOW, STILL STUBBED HERE. src/rng.c is not linked into this
 * test, and should not be: these groups are about what $18CD2 does with
 * the numbers, so a forced sequence is the point. tests/test_rng.c
 * holds the generator's own groups. */
int16_t sis_rand(int32_t bound)
{
    int16_t v;

    assert(n_rand < MAX_CALLS);
    seen_bound[n_rand] = bound;
    if (n_rand < n_forced)
        v = forced[n_rand];
    else
        v = (int16_t)(bound - 1);
    n_rand++;
    return v;
}

/* THE SCENE CLEAR IS A PORT NOW TOO, and it is in the same file as the
 * spawn, so this counts what it DID rather than that it was called:
 * every bank it paints begins with the fixed $AFFF, and reset() leaves
 * the color RAM zero. A clear that was hoisted out of the $FF test
 * paints eight banks where this expects none. */
static int painted(void)
{
    int i;
    int n = 0;

    for (i = 0; i != SIS_SCENEPAL_BANKS; i++)
        if (at_u16(SIS_PALETTE_ADDR + SIS_SCENEPAL_AT
                   + (uint32_t)i * SIS_SCENEPAL_STRIDE)
            == SIS_SCENEPAL_FIXED0)
            n++;
    return n;
}

/* $18E6C's two arguments, recorded in order. */
static int32_t seen_type[MAX_CALLS];
static int32_t seen_index[MAX_CALLS];
static int n_add;

void sis_mob_add(int32_t type, int32_t index)
{
    assert(n_add < MAX_CALLS);
    seen_type[n_add] = type;
    seen_index[n_add] = index;
    n_add++;
}

static void reset(void)
{
    memset(sis_driverec, 0x5A, sizeof sis_driverec);
    sis_attract_count[0] = 0x5A;
    n_rand = 0;
    n_forced = 0;
    n_add = 0;
    memset(seen_bound, 0, sizeof seen_bound);
    memset(forced, 0, sizeof forced);
    memset(SIS_AT(SIS_PALETTE_ADDR), 0, SIS_PALETTE_LEN);
}

static void force(const int16_t *vals, int n)
{
    int i;

    for (i = 0; i < n; i++)
        forced[i] = vals[i];
    n_forced = n;
}

int main(void)
{
    struct sis_attract_marble *b = sis_attract_all();

    image = calloc(1, IMAGE_LEN);
    assert(image != NULL);
    sis_host_image = image;

    /* ---- A: the fields, each at the top of its own bound ---------- */
    {
        reset();
        sis_attract_spawn(1, 3);

        /* A1: THE FOUR POSITION BOUNDS, IN ORDER. This is the group that
         * catches a transposed pair: swapping the x and y calls leaves
         * every other assertion in this file intact, because both
         * fields are then written from plausible numbers. */
        assert(n_rand == 4);
        assert(seen_bound[0] == 0x100);
        assert(seen_bound[1] == 0x80);
        assert(seen_bound[2] == 0x60);
        assert(seen_bound[3] == 0x60);

        /* A2: x is (rand & $FF) + $24, times sixteen. */
        assert(b[0].x == (int16_t)((0xFF + 0x24) * 0x10));

        /* A3: y is rand + $30, times sixteen. The two biases differ,
         * $24 against $30, so using one for both fails here. */
        assert(b[0].y == (int16_t)((0x7F + 0x30) * 0x10));

        /* A4: the velocities are NOT multiplied by sixteen. A fifth
         * `* 0x10` would make them 0x2F0 rather than 0x2F. */
        assert(b[0].dx == (int16_t)(0x5F - 0x30 + 0x10));
        assert(b[0].dy == (int16_t)(0x5F - 0x30 + 0x10));

        /* A5: a non-negative kind is taken as given, shifted by 11,
         * and asks the random for nothing. */
        assert(b[0].kind == (int16_t)(3u << 11));
        assert(painted() == 0);
    }

    /* ---- B: the velocity is pushed AWAY from zero ------------------ */
    {
        /* A random of 0 gives -$30, which is negative, so $10 comes
         * off: -$40. A random of $30 gives 0, which is NOT negative
         * ($18D34 branches on `bge`), so $10 goes on: +$10. The pair
         * together pin both arms AND the boundary between them, which a
         * single sample cannot.
         *
         * THE BOUNDARY IS ON dy AND ONLY ON dy. dx draws a 0 here,
         * which is -$30 after the bias and negative under either
         * comparison, so a `bgt` break aimed at dx passes: the first
         * teeth run on this file reported exactly that and read as a
         * group with no teeth until the break was aimed at the field
         * the group actually samples. */
        static const int16_t v[] = {0, 0, 0, 0x30};

        reset();
        force(v, 4);
        sis_attract_spawn(1, 0);
        assert(b[0].dx == (int16_t)-0x40);
        assert(b[0].dy == (int16_t)0x10);
    }

    /* ---- C: the three arms of the kind byte ------------------------ */
    {
        /* C1: $FF REPAINTS THE PALETTES AND DRAWS FROM EIGHT, and the
         * random's bounds are what put the two in order: eight 2s for
         * the eight banks come FIRST, then the four position bounds,
         * then the kind. A port that repainted after the record loop
         * would leave the same palettes and a different bound order. */
        reset();
        sis_attract_spawn(1, 0xFF);
        assert(painted() == SIS_SCENEPAL_BANKS);
        assert(n_rand == SIS_SCENEPAL_BANKS + 5);
        assert(seen_bound[0] == 2);
        assert(seen_bound[SIS_SCENEPAL_BANKS - 1] == 2);
        assert(seen_bound[SIS_SCENEPAL_BANKS] == 0x100);
        assert(seen_bound[SIS_SCENEPAL_BANKS + 4] == 8);
        assert(b[0].kind == (int16_t)(7u << 11));
    }
    {
        /* C2: another negative draws from TWO and does NOT clear. The
         * two facts are separate breaks: folding the arms together
         * gives a bound of 8 here, and hoisting the clear out of the
         * $FF test gives a count of 1. */
        reset();
        sis_attract_spawn(1, 0xFE);
        assert(painted() == 0);
        assert(n_rand == 5);
        assert(seen_bound[4] == 2);
        assert(b[0].kind == (int16_t)(1u << 11));
    }
    {
        /* C3: THE ARGUMENTS ARE BYTES. $1FF and $FF are the same kind
         * byte, so $1FF must clear the scene too; a port that compared
         * the whole long would miss it. */
        reset();
        sis_attract_spawn(1, 0x1FF);
        assert(painted() == SIS_SCENEPAL_BANKS);
        assert(seen_bound[SIS_SCENEPAL_BANKS + 4] == 8);
    }

    /* ---- D: the walk, the stride and the count --------------------- */
    {
        int i;

        reset();
        sis_attract_spawn(3, 1);

        /* D1: three records on a stride of ten, each written whole. */
        assert(n_rand == 4 * 3);
        for (i = 0; i < 3; i++) {
            assert(b[i].x == (int16_t)((0xFF + 0x24) * 0x10));
            assert(b[i].kind == (int16_t)(1u << 11));
        }

        /* D2: AND THE FOURTH IS UNTOUCHED, which is what makes the
         * stride checkable at all: at a stride of 8 or 12 the third
         * record would land somewhere the first two did not reach and
         * the bytes after it would differ. */
        assert(b[3].x == (int16_t)0x5A5A);
        assert(b[3].kind == (int16_t)0x5A5A);

        /* D3: every object is added as type $2C, indexed by its
         * position in the walk. */
        assert(n_add == 3);
        for (i = 0; i < 3; i++) {
            assert(seen_type[i] == 0x2C);
            assert(seen_index[i] == i);
        }

        /* D4: the count is the spawn count. */
        assert(sis_attract_count[0] == 3);
    }

    /* ---- E: a count of zero writes nothing but the count ----------- */
    {
        reset();
        sis_attract_spawn(0, 1);
        assert(n_rand == 0);
        assert(n_add == 0);
        assert(b[0].x == (int16_t)0x5A5A);
        assert(sis_attract_count[0] == 0);

        /* E1: AND $FF STILL CLEARS AT A COUNT OF ZERO, because the test
         * is before the loop. This is the one observable difference
         * between the clear sitting outside the loop and inside it. */
        reset();
        sis_attract_spawn(0, 0xFF);
        assert(painted() == SIS_SCENEPAL_BANKS);
        assert(n_rand == SIS_SCENEPAL_BANKS);
    }

    /* ---- F: the count argument is a byte too ----------------------- */
    {
        /* $103 counts three, for the same reason $1FF cleared above.
         * The loop compares bytes ($18DB8's `cmp.b`), so a port that
         * counted the long would spawn 259 and run off the region. */
        reset();
        sis_attract_spawn(0x103, 1);
        assert(n_add == 3);
        assert(sis_attract_count[0] == 3);
    }

    /* ---- G: $26CFA, the palette repaint ---------------------------- */
    {
        int i;
        int w;

        /* G1: EVERY BANK GETS FIVE WORDS, the first two fixed and the
         * last three from the table, at a stride of $20. Forcing every
         * flip to 0 pins which of the two sets each bank takes. */
        reset();
        {
            static const int16_t zeros[SIS_SCENEPAL_BANKS] = { 0 };

            force(zeros, SIS_SCENEPAL_BANKS);
        }
        sis_attract_palettes();
        for (i = 0; i != SIS_SCENEPAL_BANKS; i++) {
            uint32_t at = SIS_PALETTE_ADDR + SIS_SCENEPAL_AT
                          + (uint32_t)i * SIS_SCENEPAL_STRIDE;

            assert(at_u16(at) == SIS_SCENEPAL_FIXED0);
            assert(at_u16(at + 2u) == SIS_SCENEPAL_FIXED1);
            for (w = 0; w != SIS_SCENEPAL_WORDS; w++)
                assert(at_u16(at + 4u + (uint32_t)w * 2u)
                       == sis_scenepal[i][0][w]);
        }

        /* G2: AND THE STRIDE LEAVES THE GAP ALONE. $26D3C steps by $16
         * past the ten bytes written, so the eleventh byte of a bank is
         * untouched: a port writing the five words contiguously across
         * banks would fill this. */
        assert(at_u16(SIS_PALETTE_ADDR + SIS_SCENEPAL_AT + 10u) == 0);

        /* G3: ONE FLIP PER BANK, in bank order. Forcing the flip for
         * bank 2 alone takes that bank's SECOND set and leaves its
         * neighbors on the first. */
        reset();
        {
            static const int16_t one_at_two[SIS_SCENEPAL_BANKS] = {
                0, 0, 1, 0, 0, 0, 0, 0
            };

            force(one_at_two, SIS_SCENEPAL_BANKS);
        }
        sis_attract_palettes();
        assert(n_rand == SIS_SCENEPAL_BANKS);
        for (i = 0; i != SIS_SCENEPAL_BANKS; i++) {
            uint32_t at = SIS_PALETTE_ADDR + SIS_SCENEPAL_AT
                          + (uint32_t)i * SIS_SCENEPAL_STRIDE;
            int v = i == 2 ? 1 : 0;

            for (w = 0; w != SIS_SCENEPAL_WORDS; w++)
                assert(at_u16(at + 4u + (uint32_t)w * 2u)
                       == sis_scenepal[i][v][w]);
        }

        /* G4: THE FLIP IS INVISIBLE ON BANKS 0 AND 1 and visible on the
         * other six, which is Atari's table and not this port. It is
         * also why G3 picked bank 2: the same group written against
         * bank 0 would pass with the flip removed entirely. */
        for (i = 0; i != SIS_SCENEPAL_BANKS; i++) {
            int same = 1;

            for (w = 0; w != SIS_SCENEPAL_WORDS; w++)
                if (sis_scenepal[i][0][w] != sis_scenepal[i][1][w])
                    same = 0;
            assert(same == (i == 0 || i == 1));
        }

        /* G5: EVERY BOUND IS 2. A port asking for 8, as the kind draw
         * does, would index the same two sets and pass G1 and G3. */
        reset();
        sis_attract_palettes();
        for (i = 0; i != SIS_SCENEPAL_BANKS; i++)
            assert(seen_bound[i] == 2);

        /* G6: AND NOTHING BELOW THE FIRST BANK IS TOUCHED. $B00200 is
         * the word before, which a port that started at the bank
         * boundary rather than at $202 would write. */
        reset();
        sis_attract_palettes();
        assert(at_u16(SIS_PALETTE_ADDR + SIS_SCENEPAL_AT - 2u) == 0);
    }

    printf("test_attract: ok\n");
    return 0;
}
