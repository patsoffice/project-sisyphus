/* test_tilt.c - $1706C's eight gates and four deltas, on the host.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "tilt.h"

#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"

/* THE WHOLE ADDRESS SPACE, as a host image the cells live in.
 * sis_host_image is what SIS_AT adds to off the 68010, so a write to a
 * cell lands in this array rather than in a ROM that is not there.
 *
 * THE TABLE IS ATARI'S NOW, not staged. It used to be five distinct
 * powers of two written over $23D40, so a delta landing on the wrong
 * axis showed up in the sum as a bit; sis_tilttab is a C array since
 * the cell was converted, the staging wrote where nothing reads, and
 * every assertion below went on passing against values the routine no
 * longer loaded. The real five descend from $3000 by $400 and are
 * distinct, so a wrong index still shows, and the sums two corners add
 * stay distinct from one another.
 *
 * AND E1 NO LONGER READS PAST ANYTHING. The image was sized to $24000
 * to cover the range a signed byte index reaches, because the routine
 * loaded all four deltas before testing any gate and E1's complement
 * of $88 indexed far outside the table. src/tilt.c reads each delta
 * under the gate that consumes it, so that read is gone; the size is
 * left as it is because the cells this test writes are spread over the
 * same span. */
#define IMAGE_LEN 0x24000
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

#define T0 sis_tilttab[0]
#define T1 sis_tilttab[1]
#define T2 sis_tilttab[2]
#define T3 sis_tilttab[3]
#define T4 sis_tilttab[4]

static struct sis_player_rec *reset(void)
{
    struct sis_player_rec *rec = &sis_slots[0];

    sis_host_image = image;
    memset(sis_slots, 0, sizeof sis_slots);
    sis_supmask = 0u;
    sis_dir0 = 0u;
    sis_dir1 = 0u;
    sis_dir2 = 0u;
    sis_dir3 = 0u;
    sis_height0 = 0;
    sis_height1 = 0;
    sis_height2 = 0;
    sis_height3 = 0;
    sis_sub_x = 0u;
    sis_sub_y = 0u;
    return rec;
}

static int32_t vx_of(const struct sis_player_rec *rec)
{
    return (int32_t)rec->vel_x.all;
}

static int32_t vy_of(const struct sis_player_rec *rec)
{
    return (int32_t)rec->vel_y.all;
}

int main(void)
{
    /* ---- A: the inert block ---------------------------------------- */
    {
        struct sis_player_rec *rec = reset();

        rec->vel_x.all = 0x11112222u;
        rec->vel_y.all = 0x33334444u;
        sis_tilt_apply(rec);
        /* A0: every gate shut leaves both longs exactly as staged, and
         * the routine must still have found the record: a port writing
         * zeros back would fail this rather than passing it. */
        assert(rec->vel_x.all == 0x11112222u);
        assert(rec->vel_y.all == 0x33334444u);
    }

    /* ---- B: the four edge gates, one at a time ---------------------- */
    {
        /* B0: $40066C adds the sub_x entry to X and nothing to Y. The
         * sub-tiles are picked per gate because THE FOUR GATES CONFLICT:
         * gate 0 wants sub_x under 4 while gate 2 wants 7 minus sub_x
         * under 4, so no one pair of sub-tiles opens all four. */
        struct sis_player_rec *rec = reset();

        sis_dir0 = 1u;
        sis_height0 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 1u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T1);
        assert(vy_of(rec) == 0);
    }
    {
        /* B1: $40066E adds the NEGATED 7-minus-sub_y entry to Y. With
         * sub_y at 5 the complement is 2, so the delta is -T2 and a port
         * that indexed by sub_y would answer -T5 or T2. */
        struct sis_player_rec *rec = reset();

        sis_dir1 = 1u;
        sis_height1 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 5u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);
        assert(vy_of(rec) == -T2);
    }
    {
        /* B2: $400670 adds the NEGATED 7-minus-sub_x entry to X. */
        struct sis_player_rec *rec = reset();

        sis_dir2 = 1u;
        sis_height2 = 1;
        sis_sub_x = 5u;
        sis_sub_y = 1u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == -T2);
        assert(vy_of(rec) == 0);
    }
    {
        /* B3: $400672 adds the sub_y entry to Y. */
        struct sis_player_rec *rec = reset();

        sis_dir3 = 1u;
        sis_height3 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 3u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);
        assert(vy_of(rec) == T3);
    }

    /* ---- C: each edge gate's three conditions ----------------------- */
    {
        struct sis_player_rec *rec = reset();

        /* C0: a flag of zero is shut. */
        sis_height0 = 1;
        sis_sub_x = 1u;
        sis_dir0 = 0u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);

        /* C1: and so is a flag of 3, the first value `bge` rejects,
         * while 2 is the last it admits. */
        rec->vel_x.all = 0u;
        sis_dir0 = 3u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);

        rec->vel_x.all = 0u;
        sis_dir0 = 2u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T1);

        /* C2: THE FLAG IS SIGNED. $170F6 is `bge` after `cmpi.b #3`, so
         * $80 is negative and therefore under 3: it PASSES. A port
         * reading the byte unsigned shuts here and fails. */
        rec->vel_x.all = 0u;
        sis_dir0 = 0x80u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T1);

        /* C3: the sub-tile index gate, 3 in and 4 out. */
        rec->vel_x.all = 0u;
        sis_dir0 = 1u;
        sis_sub_x = 3u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T3);

        rec->vel_x.all = 0u;
        sis_sub_x = 4u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);

        /* C4: the height, which must be STRICTLY positive. Zero and a
         * negative are both shut, 1 is open. */
        rec->vel_x.all = 0u;
        sis_sub_x = 1u;
        sis_height0 = 0;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);

        rec->vel_x.all = 0u;
        sis_height0 = -1;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);

        rec->vel_x.all = 0u;
        sis_height0 = 1;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T1);
    }

    /* ---- D: the four corner gates ----------------------------------- */
    {
        /* D0: bit 0 adds BOTH the sub_x entry to X and the negated
         * complement-of-sub_y entry to Y, off ONE height, height0. The
         * four corners are spelled out separately because their
         * pairings do not follow the bit number. */
        struct sis_player_rec *rec = reset();

        sis_supmask = 1u;
        sis_height0 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 5u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T1);
        assert(vy_of(rec) == -T2);
    }
    {
        /* D1: bit 1, both complements, off height1. */
        struct sis_player_rec *rec = reset();

        sis_supmask = 2u;
        sis_height1 = 1;
        sis_sub_x = 5u;
        sis_sub_y = 5u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == -T2);
        assert(vy_of(rec) == -T2);
    }
    {
        /* D2: bit 2, off height2. */
        struct sis_player_rec *rec = reset();

        sis_supmask = 4u;
        sis_height2 = 1;
        sis_sub_x = 5u;
        sis_sub_y = 1u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == -T2);
        assert(vy_of(rec) == T1);
    }
    {
        /* D3: bit 3, off height3. */
        struct sis_player_rec *rec = reset();

        sis_supmask = 8u;
        sis_height3 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 3u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == T1);
        assert(vy_of(rec) == T3);
    }
    {
        /* D4: A CORNER'S HEIGHT IS ALSO STRICTLY POSITIVE. Zero shuts
         * it. The phosphor row did not separate this for a while: every
         * case it staged used $40, so a corner reading the height as
         * `>= 0` passed the whole file. */
        struct sis_player_rec *rec = reset();

        sis_supmask = 1u;
        sis_height0 = 0;
        sis_sub_x = 1u;
        sis_sub_y = 5u;
        rec->vel_x.all = 0x55u;
        rec->vel_y.all = 0x66u;
        sis_tilt_apply(rec);
        assert(rec->vel_x.all == 0x55u);
        assert(rec->vel_y.all == 0x66u);
    }
    {
        /* D5: and the mask is read BIT BY BIT, not as a truth value: a
         * byte of $10 has no corner in it and must do nothing however
         * open the heights and indices are. */
        struct sis_player_rec *rec = reset();

        sis_supmask = 0x10u;
        sis_height0 = 1;
        sis_height1 = 1;
        sis_height2 = 1;
        sis_height3 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 1u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);
        assert(vy_of(rec) == 0);
    }

    /* ---- E: accumulation and the complement's byte wrap ------------- */
    {
        /* E0: AN EDGE AND ITS CORNER BOTH FIRE, and the sub_x delta goes
         * in TWICE. Nothing collapses the two, which a port folding the
         * corners into the edges would. */
        struct sis_player_rec *rec = reset();

        sis_dir0 = 1u;
        sis_supmask = 1u;
        sis_height0 = 1;
        sis_sub_x = 1u;
        sis_sub_y = 5u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 2 * T1);
        assert(vy_of(rec) == -T2);
    }
    {
        /* E1: THE COMPLEMENT WRAPS IN A BYTE. $17092 is `sub.b`, so 7
         * minus a sub-tile of $88 is -129 kept as $7F, which is +127:
         * the "under 4" gate SHUTS, where a 32-bit subtraction would
         * have left it open at -129 and indexed far below the table. */
        struct sis_player_rec *rec = reset();

        sis_dir2 = 1u;
        sis_height2 = 1;
        sis_sub_x = 0x88u;
        sis_tilt_apply(rec);
        assert(vx_of(rec) == 0);
    }
    {
        /* E2: and the deltas are added as LONGS, so one crossing the
         * word boundary carries rather than wrapping at 16 bits. */
        struct sis_player_rec *rec = reset();

        sis_dir0 = 1u;
        sis_height0 = 1;
        sis_sub_x = 1u;
        rec->vel_x.all = 0x0000FF00u;
        sis_tilt_apply(rec);
        assert(rec->vel_x.all == 0x0000FF00u + (uint32_t)(int32_t)T1);
    }

    printf("test_tilt: ok\n");
    return 0;
}
