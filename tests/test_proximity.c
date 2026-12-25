/* $17CB8, on the host: the three sweeps and the metric under them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THE BOARD CANNOT SAY. The effects oracle sees one write, the long
 * this leaves in sis_prox_idx, and only when something is found. It
 * cannot distinguish the three arrays from each other when only one of
 * them holds a live record, and in attract and in both recordings that
 * is the usual case. The return value, which is how every caller learns
 * WHICH array, is not in the compared regions at all.
 *
 * So the array codes, the search order between them, the window's exact
 * edge and the octagonal metric are all checked here, against the real
 * record types at their real addresses.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "proximity.h"

#include "mobrec.h"
#include "players.h"
#include "recmap.h"

static int fails;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

/* EVERY CASE STARTS WITH NOTHING ALIVE. A record with status zero is
 * skipped before its position is read, so clearing the three arrays is
 * what makes each case name the records it is about. */
static void quiet(void)
{
    memset(sis_slots, 0, sizeof(sis_slots));
    memset(sis_marbrec, 0, sizeof(sis_marbrec));
    memset(sis_actorrec, 0, sizeof(sis_actorrec));
    sis_nslots = 2;
    sis_prox_idx = 0xEEEEEEEEu;
}

static void place_slot(int i, int16_t x, int16_t y)
{
    sis_slots[i].status = 1;
    sis_slots[i].pos_x.w.whole = x;
    sis_slots[i].pos_y.w.whole = y;
}

static void place_marble(int i, int16_t x, int16_t y)
{
    sis_marbrec[i].status = 1;
    sis_marbrec[i].pos_x.w.whole = x;
    sis_marbrec[i].pos_y.w.whole = y;
}

static void place_actor(int i, int16_t x, int16_t y)
{
    sis_actorrec[i].status = 1;
    sis_actorrec[i].pos_x.w.whole = x;
    sis_actorrec[i].pos_y.w.whole = y;
}

/* A1: NOTHING ALIVE ANSWERS ZERO, and leaves the index alone. $17F58's
 * fall-through is the only path that returns without writing, so a port
 * that cleared the cell up front would fail this. */
static void group_a_empty(void)
{
    quiet();
    check(sis_prox(NULL, 100, 100, 0x180) == 0, "A1 nothing alive answers 0");
    check(sis_prox_idx == 0xEEEEEEEEu, "A1 and writes no index");
}

/* B: THE THREE ARRAYS AND THEIR CODES. 1, 2 and 4, not 1, 2 and 3: the
 * answer is the TYPE BIT and $17D98, $17E3A and $17F4A are three
 * separate `moveq`. Renumbering the third to 3 fails B3 alone. */
static void group_b_array_codes(void)
{
    quiet();
    place_slot(1, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 1, "B1 a player slot answers 1");
    check(sis_prox_idx == 1u, "B1 and leaves its index");

    quiet();
    place_marble(1, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 2, "B2 a marble answers 2");
    check(sis_prox_idx == 1u, "B2 and leaves its index");

    quiet();
    place_actor(3, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 4, "B3 an actor answers 4");
    check(sis_prox_idx == 3u, "B3 and leaves its index");
}

/* C: THE ORDER BETWEEN THE ARRAYS. All three hold a record at the same
 * point; the players are swept first, so the answer is 1. Moving the
 * actor sweep above the players fails C1. */
static void group_c_order(void)
{
    quiet();
    place_slot(0, 100, 100);
    place_marble(0, 100, 100);
    place_actor(0, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 1, "C1 the players sweep first");

    quiet();
    place_marble(0, 100, 100);
    place_actor(0, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 2,
          "C2 and the marbles before the actors");
}

/* D: `self` IS SKIPPED, AND BY POINTER. $17CDA compares the record
 * ADDRESS, so passing slot 0 skips slot 0 and finds slot 1. Passing a
 * marble's address skips nothing, because only the first sweep tests it
 * - D3 is what says the test is not repeated in the other two. */
static void group_d_self(void)
{
    quiet();
    place_slot(0, 100, 100);
    check(sis_prox(&sis_slots[0], 100, 100, 0x180) == 0,
          "D1 the caller's own record is skipped");

    quiet();
    place_slot(0, 100, 100);
    place_slot(1, 100, 100);
    check(sis_prox(&sis_slots[0], 100, 100, 0x180) == 1,
          "D2 and the other slot is still found");
    check(sis_prox_idx == 1u, "D2 with its own index");

    quiet();
    place_marble(0, 100, 100);
    check(sis_prox((const struct sis_player_rec *)&sis_marbrec[0], 100, 100,
                   0x180) == 2,
          "D3 a marble is not skipped by the marble sweep");
}

/* E: THE WINDOW IS A SHIFT. $17D08 is `lsr.w #3` and the compare admits
 * a result up to 3, so |dx| up to 31 passes and 32 does not. Both edges
 * are checked because `>> 3 <= 3` and `< 32` agree here and a port that
 * wrote either would pass one edge only if the shift were wrong. */
static void group_e_window(void)
{
    quiet();
    place_slot(0, 100 + 31, 100);
    check(sis_prox(NULL, 100, 100, 0x4000) == 1, "E1 31 across is inside");

    quiet();
    place_slot(0, 100 + 32, 100);
    check(sis_prox(NULL, 100, 100, 0x4000) == 0, "E2 32 across is outside");

    quiet();
    place_slot(0, 100, 100 + 31);
    check(sis_prox(NULL, 100, 100, 0x4000) == 1, "E3 and the same down");

    quiet();
    place_slot(0, 100, 100 + 32);
    check(sis_prox(NULL, 100, 100, 0x4000) == 0, "E4 and 32 down is outside");

    /* THE WINDOW IS ABSOLUTE, and $17CFA's `bge` is why: a negative
     * difference is negated before the shift. Dropping that arm makes a
     * record to the left of the point pass the shift on a huge unsigned
     * value and fail here. */
    quiet();
    place_slot(0, 100 - 31, 100 - 31);
    check(sis_prox(NULL, 100, 100, 0x4000) == 1, "E5 and it works both ways");
}

/* F: THE METRIC. Sixteen times the larger axis plus six times the
 * smaller, so a record 10 across and 4 down is at 10*16 + 4*6 = 184, and
 * a radius of 185 finds it while 184 does not: $17D8E branches away on
 * unsigned less-or-SAME, so the bound is exclusive.
 *
 * THE AXES ARE NOT SYMMETRIC IN THE FORMULA but the answer is, because
 * the arm is chosen by which is larger. F3 is the swap, and it is the
 * case that fails if both arms use the same operand. */
static void group_f_metric(void)
{
    quiet();
    place_slot(0, 110, 104);
    check(sis_prox(NULL, 100, 100, 185) == 1, "F1 at 184 a radius of 185 hits");

    quiet();
    place_slot(0, 110, 104);
    check(sis_prox(NULL, 100, 100, 184) == 0,
          "F2 and 184 does not, the bound being exclusive");

    quiet();
    place_slot(0, 104, 110);
    check(sis_prox(NULL, 100, 100, 185) == 1, "F3 the axes swap to the same");
    quiet();
    place_slot(0, 104, 110);
    check(sis_prox(NULL, 100, 100, 184) == 0, "F3 on both sides of the bound");

    /* EQUAL AXES TAKE THE SECOND ARM, which sums to the same thing, so
     * this pins the value and not the branch: 8*16 + 8*6 = 176. */
    quiet();
    place_slot(0, 108, 108);
    check(sis_prox(NULL, 100, 100, 177) == 1, "F4 equal axes give 176");
    quiet();
    place_slot(0, 108, 108);
    check(sis_prox(NULL, 100, 100, 176) == 0, "F4 and 176 is outside");
}

/* G: THE COUNTS. sis_nslots bounds the first sweep and nothing else
 * does, so a live slot 1 is invisible when the cell says one. The other
 * two sweeps are bounded by the map's counts, which no cell can shrink. */
static void group_g_counts(void)
{
    quiet();
    sis_nslots = 1;
    place_slot(1, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 0,
          "G1 sis_nslots bounds the player sweep");

    quiet();
    sis_nslots = 2;
    place_slot(1, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 1, "G1 and two reaches slot 1");

    /* ZERO SLOTS IS NOT AN EMPTY SWEEP BY ACCIDENT: $17DB4 is a `bne`,
     * so the loop tests before the body and a count of zero runs none of
     * it, rather than wrapping a byte counter around 256 records. */
    quiet();
    sis_nslots = 0;
    place_slot(0, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 0, "G2 zero slots sweeps none");

    /* THE LAST ACTOR IS REACHED. Four of them, so index 3 must be swept;
     * a bound of three fails this and nothing else here. */
    quiet();
    place_actor(SIS_ACTORREC_COUNT - 1, 100, 100);
    check(sis_prox(NULL, 100, 100, 0x180) == 4, "G3 the last actor is swept");
    check(sis_prox_idx == (uint32_t)(SIS_ACTORREC_COUNT - 1),
          "G3 and reports its index");
}

/* H: STATUS ZERO IS SKIPPED BEFORE THE POSITION IS READ. A record parked
 * exactly on the point with status zero answers nothing. */
static void group_h_status(void)
{
    quiet();
    place_slot(0, 100, 100);
    sis_slots[0].status = 0;
    place_marble(0, 100, 100);
    sis_marbrec[0].status = 0;
    place_actor(0, 100, 100);
    sis_actorrec[0].status = 0;
    check(sis_prox(NULL, 100, 100, 0x180) == 0, "H1 status zero is skipped");

    /* ANY NONZERO STATUS COUNTS: $17CE0 is a `tst.b`, not a compare
     * against one, so a port that tested `== 1` would fail this. */
    quiet();
    place_slot(0, 100, 100);
    sis_slots[0].status = 0x5A;
    check(sis_prox(NULL, 100, 100, 0x180) == 1, "H2 and any nonzero counts");
}

int main(void)
{
    group_a_empty();
    group_b_array_codes();
    group_c_order();
    group_d_self();
    group_e_window();
    group_f_metric();
    group_g_counts();
    group_h_status();

    if (fails != 0) {
        printf("test_proximity: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_proximity: ok\n");
    return 0;
}
