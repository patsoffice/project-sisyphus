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
 * AN ABSENT KEY NEVER RETURNS, AND THAT IS THE ROM'S BEHAVIOR TOO,
 * so do not "fix" it. $1AC14 halves the step and $1AC16 branches
 * back unconditionally; the only exit in the whole routine is the
 * `beq` at $1ABF6. Once the step reaches zero the cursor is pinned
 * at whichever bound it was clamped to and the compare repeats
 * forever. Atari's callers only ever ask for a class that the
 * level's own table holds, so the case does not arise on a real
 * cartridge - but a FIXTURE can ask for one it did not stage, and
 * diff_1a444 did: it staged two classes of zero and then handed a
 * row whose code was $FFFF, which hung the board rather than
 * failing a vector. Bounding the loop here would make this routine
 * disagree with $1ABD4 for the one input that reaches the
 * difference, which is a divergence and not a repair.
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

/* THE BAND, $1AA84 through $1AAC0 FOUR TIMES. A zero corner is exempt;
 * any other must satisfy `ref - 64 <= v` and `v < ref + 64`, which the
 * ROM spells as a `bgt` on the low bound and a `ble` on the high one,
 * so the window is half open at the top: ref + 64 itself is out. */
static int tclass_in_band(int16_t v, int16_t lo, int16_t hi)
{
    return v == 0 || (lo <= v && v < hi);
}

/* $1AB7C. THE GENERAL PATH: bias every non-zero corner by $80 - ref,
 * pack the four into a long, and find that long in the level's key
 * table. The answer is a BYTE OFFSET into the same table, which is
 * what $177F8 later adds back to the same base to read the pair out.
 *
 * THE TERMINATOR IS TESTED ONE ENTRY BEHIND THE KEY. $1ABAA compares
 * entry i against -1 while $1ABB2 compares entry i+1 against the key,
 * and both exits report the same offset: four bytes past whichever
 * entry stopped the walk. Entry 0 is therefore never compared against
 * a key, and a table whose first entry is -1 answers 4 rather than 0. */
static int16_t tclass_general(const uint8_t *keytab, int16_t r, int16_t c0,
                              int16_t c1, int16_t c2, int16_t c3)
{
    const int16_t bias = (int16_t)(0x80 - r);
    uint16_t hw;
    uint16_t lw;
    uint32_t key;
    uint32_t off = 0;

    if (c1 != 0) {
        c1 = (int16_t)(c1 + bias);
    }
    if (c2 != 0) {
        c2 = (int16_t)(c2 + bias);
    }
    if (c3 != 0) {
        c3 = (int16_t)(c3 + bias);
    }
    if (c0 != 0) {
        c0 = (int16_t)(c0 + bias);
    }

    /* $1AB9A. AN ADD AND NOT AN OR, and the shift is a word one: a
     * biased corner above $FF carries into the byte above it and a
     * corner above $FF loses its top bits, both of which the ROM does
     * and neither of which an or-and-mask would. */
    hw = (uint16_t)((uint16_t)((uint16_t)c1 << 8) + (uint16_t)c2);
    lw = (uint16_t)((uint16_t)((uint16_t)c3 << 8) + (uint16_t)c0);
    key = ((uint32_t)hw << 16) | (uint32_t)lw;

    for (;;) {
        const uint32_t here = rd_be32(keytab + off);

        off += 4u;
        if (here == 0xFFFFFFFFu) {
            break;
        }
        if (rd_be32(keytab + off) == key) {
            break;
        }
    }

    /* $1ABB8 is `sub.w D6w,D1w`, a WORD subtract of the base, so the
     * offset wraps at 64K rather than widening. */
    return (int16_t)(uint16_t)off;
}

/* $1AB0A. THE TWO-VALUE BAND CODE, or a refusal. Returns zero when the
 * pair cannot be classified and the caller must fall to the general
 * path, which is the ROM's two branches to $1AB7C from inside this
 * block. Written as a refusal rather than a `goto` because the general
 * path has four entries in all and only these two are conditional on
 * work done here.
 *
 * THE DIFFERENCE OF $1000 IS A SENTINEL, not a measurement: $1AB14 and
 * $1AB26 use it when the SMALLER of the two values is zero, and $1AB30
 * turns it into band index 31 without consulting sis_difftab. A real
 * difference reaches the table only in [1, $60]. */
static int tclass_pair(int16_t r, int16_t c0, int16_t c1, int16_t c2,
                       int16_t c3, int16_t other, int16_t *out)
{
    int16_t larger;
    int16_t diff;
    int16_t idx;
    int16_t code;

    /* $1AB0A branches on `ble`, so an equal pair takes `other`. */
    if (c0 > other) {
        larger = c0;
        diff = (int16_t)(other == 0 ? 0x1000 : c0 - other);
    } else {
        larger = other;
        diff = (int16_t)(c0 == 0 ? 0x1000 : other - c0);
    }

    if (diff == 0x1000) {
        idx = 31;
    } else if (diff > 0x60) {
        return 0;
    } else {
        /* $1AB40. The band for this difference, or a refusal.
         *
         * THE INDEX CANNOT LEAVE THE TABLE, which is what lets this be
         * a bare subscript: the two arms above take every difference
         * that is $1000 or over $60, so what reaches here is in
         * [1, $60] against 97 entries.
         *
         * Carrying the table cost nothing to read: 10463 cycles over
         * the whole routine against 10471 through the bus, measured on
         * the band-code case that diff_1aa38 stages. */
        idx = sis_difftab[(uint16_t)diff];
        /* $1AB4C. A negative table entry means the difference has no
         * band, which is a refusal and not an index. */
        if (idx < 0) {
            return 0;
        }
    }

    /* $1AB4E. The larger against the reference, the band in the bits
     * above it, and then one bit per corner that holds the larger. A
     * corner can set more than one. */
    code = (int16_t)((int16_t)((int16_t)(larger - r) + 0x40)
                     + (int16_t)(idx << 7));
    if (larger == c1) {
        code = (int16_t)(code + 0x1000);
    }
    if (larger == c2) {
        code = (int16_t)(code + 0x2000);
    }
    if (larger == c3) {
        code = (int16_t)(code + 0x4000);
    }
    if (larger == c0) {
        code = (int16_t)(code + (int16_t)0x8000);
    }

    *out = code;
    return 1;
}

/* $1AA38, tagged for tools/audit.py (FUN_0001aa38).
 *
 * FIVE WAYS TO A CLASS CODE, tried in this order, and the first that
 * fits wins:
 *
 *   corner 0 non-zero and under $1000   the code IS corner 0
 *   any corner outside the band         the general path
 *   all four equal                      corner 0 - ref - $FC0,
 *                                       or 0 when they are all 0
 *   exactly two distinct values         the band code above, which can
 *                                       itself refuse
 *   anything else                       the general path
 *
 * Whatever the path, the code goes to sis_tsearch and ITS index is
 * what lands in the group. The first test is signed, so a NEGATIVE
 * corner 0 takes the quick exit with itself as the code. */
void sis_tclassify(int32_t flag, int32_t ref, struct sis_tilegroup *g)
{
    const uint8_t *const keytab =
        SIS_AS_CONST(uint8_t, sis_lvlrec->keytab_ptr);
    const int16_t r = (int16_t)ref;
    const int16_t lo = (int16_t)(r - 0x40);
    const int16_t hi = (int16_t)(r + 0x40);
    const int16_t last = (int16_t)flag;
    int16_t n = SIS_TCLASS_GROUPS;

    for (;;) {
        int16_t c0;
        int16_t c1;
        int16_t c2;
        int16_t c3;
        int16_t code;

        /* $1AA50. The count reaches 0 with one group still to go, and
         * -1 only after that group has been done. */
        n--;
        if (n <= 0) {
            if (n < 0) {
                return;
            }
            if (last != 0) {
                g->corner[0] = 0;
                return;
            }
        }

        c0 = g->corner[0];
        c1 = g->corner[1];
        c2 = g->corner[2];
        c3 = g->corner[3];
        code = c0;

        if (c0 == 0 || c0 >= 0x1000) {
            int classified = 0;

            if (tclass_in_band(c0, lo, hi) && tclass_in_band(c1, lo, hi)
                && tclass_in_band(c2, lo, hi) && tclass_in_band(c3, lo, hi)) {
                if (c1 == c0 && c2 == c1 && c3 == c2) {
                    if (c0 != 0) {
                        code = (int16_t)((int16_t)(c0 - r) - 0xFC0);
                    }
                    classified = 1;
                } else {
                    /* $1AAE0. The other value is the first of the three
                     * that differs from corner 0. All four being equal
                     * is already gone, so one of them does. */
                    int16_t other;

                    if (c0 != c1) {
                        other = c1;
                    } else if (c0 != c2) {
                        other = c2;
                    } else {
                        other = c3;
                    }

                    /* $1AAF8. Two distinct values and no more, which is
                     * every remaining corner being one of the pair. */
                    if (((c2 == c0) || (c2 == other))
                        && ((c3 == c0) || (c3 == other))) {
                        classified = tclass_pair(r, c0, c1, c2, c3, other,
                                                 &code);
                    }
                }
            }

            if (classified == 0) {
                code = tclass_general(keytab, r, c0, c1, c2, c3);
            }
        }

        g->corner[0] = (int16_t)sis_tsearch(code);
        g++;
    }
}
