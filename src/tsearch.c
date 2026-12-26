/* $1ABD4, the terrain class search.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tsearch.h"

#include "recmap.h"

/* $1ABD4, tagged for tools/audit.py (FUN_0001abd4).
 *
 * A BINARY SEARCH WRITTEN AS A POWER-OF-TWO WALK rather than as a
 * halving interval: the cursor starts at the first entry with a step of
 * 1024 bytes, moves a WHOLE STEP toward the key, is clamped back inside
 * the two bounds, and the step halves. Ten steps from 512 words reach
 * any index a 1024-entry table has, and the clamp is what makes it work
 * on a table that is not a power of two: a 300-entry search for 7
 * reaches index -85 and index 512 on its way down, and the clamp is the
 * only thing that keeps either from being read.
 *
 * THE COMPARISON IS UNSIGNED. $1ABF0 is `bcc`, so the table is sorted
 * that way and an entry of $8004 orders above one of $7FFC rather than
 * beneath it. Every staged table in the differential used to hold small
 * ascending values, so a signed compare passed all eleven of its
 * vectors; the three that cross $8000 were added with this port.
 *
 * THE CURSOR IS AN INTEGER, NOT A POINTER, and that is not a style
 * choice. $1AC06 exists precisely because A2 is OUT OF RANGE when it
 * runs, and C does not define forming such a pointer even where nothing
 * dereferences it. Integer arithmetic on uintptr_t is defined, wraps
 * where the 68010's address arithmetic wraps, and keeps the ROM's
 * BYTE step rather than a word one, so the halving sequence is the
 * ROM's exactly - 1024 down to 1 - including the final odd step that
 * only an absent key could reach.
 *
 * THE BOUNDS ARE READ AS ABSOLUTES. The map's note on
 * sis_tsearch_bounds records what the previous attempt cost by
 * threading the pair through a context struct: two pointer loads and
 * two indexed reads per call, most of a 2.55x ratio.
 *
 * COST: 181 cycles against the ROM's 153, 1.18x, and that is GCC's
 * floor for this routine rather than this shape's cost. Eight were
 * measured. A cursor kept as a `const uint16_t *` with the move and
 * its clamp folded into one guarded test reads 211; the same pointer
 * form with the ROM's move-then-clamp, which is the undefined one,
 * also reads 211, so the undefined version buys nothing. Moving to an
 * integer cursor reads 195. Testing EQUALITY FIRST reads 181, because
 * GCC then emits one `cmpw` and branches twice off the same flags
 * instead of comparing again at the branch target. Three further
 * shapes - dereferencing in both tests, and clamping inside each arm -
 * all read 181 as well.
 *
 * WHAT THE LAST 28 CYCLES ARE, since no C shape reached them: the ROM
 * fuses the load into `cmp.w (A2),D1`, which costs 8 cycles where our
 * `movew (a0),d3` plus `cmpw %d2,%d3` costs 12. That extra register
 * also pushes the allocator to save TWO callee-saved registers where
 * the ROM saves one, which is another four moves a call. Both are the
 * same cause, and neither is reachable by rewriting the C. */
int32_t sis_tsearch(int32_t key)
{
    const uintptr_t lo = (uintptr_t)sis_tsearch_bounds[0];
    const uintptr_t hi = (uintptr_t)sis_tsearch_bounds[1];
    const uint16_t k = (uint16_t)key;
    uintptr_t cur = lo;
    uint32_t bstep = 1024u;

    for (;;) {
        const uint16_t v = *(const uint16_t *)cur;

        if (k == v) {
            return (int32_t)((cur - lo) >> 1);
        }
        cur = k < v ? cur - bstep : cur + bstep;

        /* $1AC06 CLAMPS HIGH FIRST AND LOW SECOND. Only one of the two
         * can fire after a given move - a step down cannot break the
         * high bound - so the order is the ROM's rather than a
         * decision. */
        if (cur > hi) {
            cur = hi;
        } else if (cur < lo) {
            cur = lo;
        }

        bstep >>= 1;
    }
}
