/* $17CB8: is any other live record near a point?
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE FIVE ROUTINES ASK IT. $17934, $253EC, $262B2,
 * $2637A and $29CCE all call this, and they belong to different chains:
 * the respawn search, the per-mode tick and the sight builder. A scan
 * every one of them reaches is not any one of their files' work.
 */

#include <stdint.h>

#include "proximity.h"

#include "mobrec.h"
#include "players.h"
#include "recmap.h"  /* sis_slots, sis_nslots, sis_marbrec, sis_actorrec */

/* THE WINDOW AND THE DISTANCE, which the ROM writes out three times.
 *
 * Atari's object code has this inlined into each of the three sweeps,
 * identically, which is what a C compiler does to a small static helper
 * and not what a hand assembler does to a loop body. So one function
 * here is the shape their source had, and the three call sites below
 * differ only in the array they walk.
 *
 * THE WINDOW IS A SHIFT, NOT A COMPARE: $17D08 is `lsr.w #3` and $17D0C
 * compares the result against 3, branching away on UNSIGNED greater. So
 * the test is |d| >> 3 <= 3, which admits |d| up to 31 and is not the
 * same as |d| <= 31 for any other reason - a port that wrote `< 32`
 * would agree here and stop agreeing if the shift ever changed.
 *
 * THE ABSOLUTE VALUE IS TAKEN ON A LONG AND USED AS A WORD. $17CFC zero
 * extends the word into a long and $17D00 is `neg.l`, so a negative
 * difference leaves $FFFF in the high half; $17D42's `move.w` then
 * discards it. The garbage never reaches the arithmetic, which is why
 * this works in 16 bits throughout, and it is worth saying because the
 * decompiler renders that pair as a 12-bit mask that is not there.
 *
 * THE METRIC IS OCTAGONAL: sixteen times the larger axis plus six times
 * the smaller, built as `(min * 16) >> 3` times three so that no
 * multiply by six appears. $17D60 picks the arm with `cmp.w` and `bls`,
 * so EQUAL takes the second arm; with both axes equal the two arms give
 * the same sum, which is why that choice is invisible here and is
 * recorded rather than tested. */
static int sis_prox_near(int16_t rx, int16_t ry, int16_t x, int16_t y,
                         int32_t radius)
{
    int16_t dx = (int16_t)(rx - x);
    int16_t dy = (int16_t)(ry - y);
    uint16_t adx = (uint16_t)(dx < 0 ? -dx : dx);
    uint16_t ady = (uint16_t)(dy < 0 ? -dy : dy);
    uint32_t d;

    /* THE WINDOW IS THIS ROUTINE'S AND NOT THE METRIC'S. $2637A computes
     * the same distance with no window at all, which is why the two are
     * separate functions here: the early exits are $17D04 and $17D1A,
     * inside this routine, and nothing in $2637A corresponds to them. */
    if ((uint16_t)(adx >> 3) > 3u) {
        return 0;
    }
    if ((uint16_t)(ady >> 3) > 3u) {
        return 0;
    }

    d = sis_prox_metric(adx, ady);

    /* $17D8A SIGN-EXTENDS THE RADIUS AND $17D8C COMPARES LONGS, then
     * $17D8E branches away on unsigned less-or-same. So a negative
     * radius becomes a huge unsigned bound and admits everything inside
     * the window, which is the ROM's behavior and not an accident worth
     * correcting. Every live call site passes $180. */
    return d < (uint32_t)(int32_t)(int16_t)radius;
}

/* $17CB8, tagged for tools/audit.py (FUN_00017cb8).
 *
 * THREE SWEEPS IN ORDER, AND THE ORDER IS THE ANSWER. A point inside two
 * arrays answers for the first one reached, so the players win over the
 * marbles and the marbles over the actors. Nothing here sorts by
 * distance: the first record within the radius ends the scan.
 *
 * THE COUNTS COME FROM THREE DIFFERENT PLACES, which is why they are
 * spelled three different ways. The players are bounded by sis_nslots,
 * a cell the game writes; the marbles by the map's count of two; the
 * actors by four. $17DB4, $17E4C and $17F58 are the three loop tests,
 * and only the first reads RAM.
 *
 * `!=` AND NOT `<`, as everywhere in this chain: $17DB4 is a `bne.w`.
 * The ROM's counter is a byte it sign-extends at $17DAC before the
 * compare, so a count above 127 would walk the wrong way; sis_nslots
 * holds 1 or 2 and the array is two records, so indexing it says the
 * same thing as the ROM's pointer step of $E2. */
int32_t sis_prox(const struct sis_player_rec *self, int32_t x, int32_t y,
                 int32_t radius)
{
    int16_t px = (int16_t)x;
    int16_t py = (int16_t)y;
    uint16_t i;

    for (i = 0; i != sis_nslots; i++) {
        const struct sis_player_rec *p = &sis_slots[i];

        if (p != self && p->status != 0
            && sis_prox_near(p->pos_x.w.whole, p->pos_y.w.whole, px, py,
                             radius)) {
            sis_prox_idx = (uint32_t)(int32_t)(int16_t)i;
            return 1;
        }
    }

    for (i = 0; i != SIS_MARBREC_COUNT; i++) {
        const struct sis_marble_rec *m = &sis_marbrec[i];

        if (m->status != 0
            && sis_prox_near(m->pos_x.w.whole, m->pos_y.w.whole, px, py,
                             radius)) {
            sis_prox_idx = (uint32_t)(int32_t)(int16_t)i;
            return 2;
        }
    }

    for (i = 0; i != SIS_ACTORREC_COUNT; i++) {
        const struct sis_actor_rec *a = &sis_actorrec[i];

        if (a->status != 0
            && sis_prox_near(a->pos_x.w.whole, a->pos_y.w.whole, px, py,
                             radius)) {
            sis_prox_idx = (uint32_t)(int32_t)(int16_t)i;
            return 4;
        }
    }

    return 0;
}
