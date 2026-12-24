/* $18E6C: add a motion object to the list.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "display_mob.h"

#include "recmap.h" /* the typed cells: sis_dlist, sis_olist */
#include "romcall.h"

/* The display list's last index, which is NOT its last byte. $18EA4 and
 * $18ED4 bound the scan at base + $1F, so the scan gives up at index 31
 * of a 32-byte list; $18F2A bounds the shift one lower, at base + $1E,
 * so a copy writes index 31 at the most and never runs off the end.
 * The two bounds differ by one ON PURPOSE and spelling them as one
 * number is how a port writes past the list. */
#define DLIST_SCAN_END 0x1F
#define DLIST_COPY_END 0x1E

/* $1A80A, tagged for tools/audit.py (FUN_0001a80a).
 *
 * The painter's-order comparison: should `cand` be drawn before
 * `existing`? Both $18E6C, which inserts, and $1A7A8, which swaps, ask
 * this and nothing else does: those are its only two call sites.
 *
 * THE SORT KEY IS THE SUM OF THE THREE AXES. $1A816 through $1A86C
 * build four of them, `lo[0]+lo[1]+lo[2]` and `hi[0]+hi[1]+hi[2]` for
 * each record, and the first two comparisons are an overlap test on
 * that sum. For an isometric projection the sum of the three world axes
 * IS the distance along the view axis, which is why one add per corner
 * settles most pairs before any per-axis work happens.
 *
 * THE SUMS ARE 32-BIT AND ATARI MADE THEM SO. Every term arrives
 * through `ext.l` and every add is `add.l`, which is not the usual
 * narrowing this project wants: three signed words reach 98301 and a
 * word sum would wrap. There is no divide here, so `add.l` is native
 * and the width costs nothing.
 *
 * THEN THE SAME TEST PER AXIS, in the order 1, 0, 2. Each pair asks
 * whether one box lies wholly past the other on that axis and answers
 * at once if it does; falling through all three means the boxes
 * genuinely overlap, and $1A8C6 then answers 1.
 *
 * EVERY SUM IS BUILT BEFORE THE FIRST BRANCH, which is the ROM's own
 * shape: $1A86E is the first comparison and all four sums are complete
 * by then. Computing them lazily would be the cheaper C and a different
 * routine, the way precomputing past a `tst/beq` cost $1706C 208 cycles
 * a call in the other direction.
 */
int32_t sis_mob_precedes(const struct sis_mob *existing,
                         const struct sis_mob *cand)
{
    int32_t cand_near = cand->lo[0] + cand->lo[1] + cand->lo[2];
    int32_t cand_far = cand->hi[0] + cand->hi[1] + cand->hi[2];
    int32_t ex_near = existing->lo[0] + existing->lo[1] + existing->lo[2];
    int32_t ex_far = existing->hi[0] + existing->hi[1] + existing->hi[2];

    /* $1A86E `cmp.l D2,D3` with `bgt` OUT, so the equal case answers 0
     * and the strict case carries on. EVERY COMPARISON IN THIS ROUTINE
     * IS ON ITS BOUNDARY and each one is held by a vector built so that
     * loosening it answers the other way: group J of tests/test_setup.c,
     * J1 and J2 for these two sums and J3 to J7 for the axes. Three of
     * those vectors had to be rebuilt, because a first draft put boxes
     * one apart and the loosened code still reached the same answer by a
     * later branch. */
    if (ex_far <= cand_near)
        return 0;
    if (cand_far <= ex_near)
        return 1;

    if (cand->lo[1] >= existing->hi[1])
        return 0;
    if (existing->lo[1] >= cand->hi[1])
        return 1;
    if (cand->lo[0] >= existing->hi[0])
        return 0;
    if (existing->lo[0] >= cand->hi[0])
        return 1;
    if (cand->lo[2] >= existing->hi[2])
        return 0;
    return 1;
}

/* $1A7A8, tagged for tools/audit.py (FUN_0001a7a8).
 *
 * ONE PASS of a gapped exchange sort over the display list: walk a pair
 * of cursors `gap` apart and swap whenever the farther entry's object
 * draws before the nearer one's. $26FA4 through $26FBC call it three
 * times a frame with gaps of 1, 2 and 3, in THAT order, which is a
 * sequence that rises rather than falls and therefore does not finish
 * the job. It does not have to: $18E6C inserts in order, so the list
 * arrives nearly sorted and these three passes carry it the short
 * distance the objects moved.
 *
 * THE GAP IS A LONG READ AS A BYTE. $1A7AE is `move.b (0x17,SP),D0`,
 * which is the low byte of the first long argument past the sixteen
 * `movem.l` saved and the return address, and the three callers push
 * `pea (N).w`. Same shape as $18E6C's two arguments.
 *
 * TWO TERMINATOR TESTS, NOT ONE, and they are the loop's real bound:
 * $1A7C6 tests the near cursor and $1A7CC the far one, both before any
 * comparison. The list's $FF stops the pass wherever it sits.
 *
 * THE NEAR CURSOR'S BOUND CHECK IS DEAD FOR EVERY GAP THE GAME PASSES,
 * and it is here because the ROM has it. $1A7FA compares the near
 * cursor against base + $20 and $1A800 the far one; since the far
 * cursor is always `gap` ahead, it reaches the end first for any gap of
 * 1 or more, so only $1A800 ever fires. $1A7FA is what would stop a
 * call with a gap of 0, where the two cursors are the same byte.
 */
void sis_mob_sortpass(int32_t gap)
{
    uint8_t *at = &sis_dlist[0];
    uint8_t *ahead = &sis_dlist[(uint8_t)gap];
    const uint8_t *const end = &sis_dlist[SIS_DLIST_LEN];

    for (;;) {
        if (*at == 0xFF)
            break;
        if (*ahead == 0xFF)
            break;

        /* THE FAR ENTRY IS THE CANDIDATE. $1A7D8 pushes the far
         * record first and $1A7E2 the near one, and the last push is
         * the first argument, so the NEAR record is $1A80A's
         * `existing` and the far one its `cand`. Swapping these two
         * reverses the sort. */
        if (sis_mob_precedes(&sis_olist[*at], &sis_olist[*ahead]) != 0) {
            uint8_t t = *at;

            *at = *ahead;
            *ahead = t;
        }

        if (++at == end)
            break;
        if (++ahead == end)
            break;
    }
}

/* $18E6C, tagged for tools/audit.py (FUN_00018e6c).
 *
 * Take a free motion object, write the (type, index) pair into it,
 * and splice its index into the display list at the point the ordering
 * puts it.
 *
 * THE STAGED RECORD IS A WHOLE OBJECT, and its size is the proof.
 * $18E6C opens `link.w A6,#-$E`, which reserves FOURTEEN bytes, and
 * $18E90 passes the base of them to $1B12A. $18E88 and $18E8C fill in
 * only the first two, so the kind and index are what this routine
 * supplies and the other twelve are what $1B12A computes: the extents
 * it derives from the kind. A `uint8_t pair[2]` here is not a smaller
 * version of that, it is a buffer overrun - $1B12A wrote twelve bytes
 * past it and through this function's own return address, which the
 * effects oracle caught as an address error at the `rts`.
 *
 * SO THE $E IS SAID TWICE. The object list's stride gives 14 and this
 * frame gives 14, from different instructions, and struct sis_mob is
 * what both of them are describing.
 *
 * THE ROM'S TABLE AT $1F0E2 IS NOT CARRIED. $18EB8 indexes it by the
 * list entry after an `asl.l #2`, and every one of its 31 longs is
 * $4001DC + i * $E: the object list's own base and stride, which is to
 * say `&sis_olist[entry]`. Checked entry by entry, and entry 31 is
 * $400380, whose record ends exactly at the $1B2 bound. A table whose
 * contents are a base and a stride holds nothing the array does not, so
 * this computes the pointer rather than emitting the table.
 */
void sis_mob_add(int32_t type, int32_t index)
{
    struct sis_mob staged;
    uint8_t kind = (uint8_t)type;
    uint8_t which = (uint8_t)index;
    int16_t at;
    uint8_t i;

    /* THE OTHER TWELVE BYTES ARE LEFT ALONE, as the ROM leaves them:
     * $18E88 and $18E8C write the two and nothing clears the rest
     * before $1B12A fills it. Zeroing them here would be a write Atari
     * does not make, and the oracle compares every write. */
    staged.kind = kind;
    staged.index = which;
    sis_rom_1b12a(&staged);

    /* WHERE IT BELONGS IN THE LIST. Three ways out, in the ROM's own
     * order: a terminator, the end of the list, or an entry the
     * comparison puts after this one. */
    for (at = 0;; at++) {
        if (sis_dlist[at] == 0xFF)
            break;
        if (at >= DLIST_SCAN_END)
            break;
        if (sis_mob_precedes(&sis_olist[sis_dlist[at]], &staged) != 0)
            break;
    }
    if (at >= DLIST_SCAN_END)
        return;

    /* A FREE ENTRY, or nothing to do. $18EE2 tests before it steps, so
     * the search covers 0 through 30 and gives up on the 31st. The ROM
     * reads one byte past the array on that last turn and then returns
     * whatever it finds; the read cannot change the answer, so it is
     * not reproduced. */
    for (i = 0; i < SIS_OLIST_COUNT && sis_olist[i].kind != 0; i++)
        ;
    if (i >= SIS_OLIST_COUNT)
        return;

    sis_olist[i].kind = kind;
    sis_olist[i].index = which;

    /* MAKE ROOM, FROM THE BACK. $18F06 skips the shift when the
     * insertion point is already the terminator, since there is nothing
     * above it to move. */
    if (sis_dlist[at] != 0xFF) {
        int16_t last;

        for (last = (int16_t)(at + 1); last < DLIST_SCAN_END; last++)
            if (sis_dlist[last] == 0xFF)
                break;
        for (last--; last >= at; last--)
            if (last < DLIST_COPY_END)
                sis_dlist[last + 1] = sis_dlist[last];
    }
    sis_dlist[at] = i;
}
