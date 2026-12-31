/* $1706C: the slope push, which the ground under a marble adds to its
 * velocity.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tilt.h"

#include "membus.h"
#include "memmap.h"
#include "recmap.h"
#include "players.h"

/* $1706C, tagged for tools/audit.py (FUN_0001706c).
 *
 * EIGHT GATES OVER FOUR DELTAS, and the shape is the whole routine:
 * four EDGE gates, one per direction byte, each adding one delta to one
 * axis, then four CORNER gates off a bitmask, each adding two deltas to
 * both axes. One call site, in sis_marble_roll.
 *
 * ATARI READS ALL FOUR TABLE ENTRIES BEFORE ANY GATE IS TESTED, and
 * THIS PORT NO LONGER DOES. $170A6 through $170E2 do the four loads and
 * $170E6 is the first `tst.b`. The table is five words and the four
 * indices are SIGNED BYTES that the gates admit only at 0 to 3, so on
 * the board an index of 4 is loaded and discarded and anything above
 * reads into the long pointers at $23D4A that $17360 owns.
 *
 * WHY THE ORDER WENT. The entries used to be read from the image, where
 * any index is just an address; they are sis_tilttab now, and an index
 * of -120 into a five-word array is undefined in C whatever the board
 * would have done with it. Bounding the index is what makes the read
 * legal, and a bounded read has to sit inside the gate that bounds it.
 *
 * SO THE DIVERGENCE IS IN THE ACCESSES, NOT THE VALUES: every value a
 * reachable index yields is unchanged, and no gate here compares access
 * sequences - ab_sub's `inputs` compares contents. A read trace over
 * $170A6 would see it, and if one is ever written this is the routine
 * it will name first.
 *
 * THAT IS NOT A LICENSE TO PRECOMPUTE THE GATES. The four direction
 * bytes and the four heights are read INSIDE their arms, where the ROM
 * reads them, because `tst.b` and `beq` skip the rest of an arm: 208
 * cycles a call were spent once by hoisting reads that a closed gate
 * never makes. Moving the four loads into their gates is the one
 * deliberate break of the thirteen that diff_1706c does not catch, and
 * it cannot: no value changes, only which addresses are touched.
 *
 * THE INDICES CROSS. Two of the four are a sub-tile byte and two are
 * its complement against 7, and they are not paired the way the arms
 * suggest: $17092 computes 7 minus sub_y and $1709A computes 7 minus
 * sub_x, so the delta an arm adds to x can be indexed by the y byte.
 * Each arm below names its delta rather than deriving it.
 *
 * NEGATED AS A LONG AND KEPT AS A WORD. $170C2 and $170D6 are `neg.l`
 * on a sign-extended word and what survives is the low word, so the two
 * negative deltas are `(int16_t)-entry` and not `-(int32_t)entry`.
 * NOTHING CAN TELL THEM APART HERE, and the reason is the data rather
 * than the vectors: the two part only on a word with bit 15 set, and
 * across the whole range the signed byte index can reach, $23C40 to
 * $23E3E, the ROM holds not one. Widening the negation passes
 * diff_1706c's 213 cases for that reason and not for want of a wider
 * sweep. The ROM's spelling is kept because an edit to that data would
 * part them.
 *
 * EVERY GATE IS SIGNED. $170F6, $170FC and $17104 are `bge`, `bge` and
 * `ble` after `cmpi.b #3`, `cmpi.b #4` and `tst.w`, so a direction byte
 * passes below 3, a sub-tile index below 4, and a height STRICTLY above
 * zero, all as signed comparisons.
 *
 * 0.92x, 661 cycles against 713, planted from the stock set's own
 * snapshot. Reading the gates lazily is most of that: the ROM's own
 * eager loads are four table reads it often does not need, and keeping
 * them while skipping the gate reads is what leaves us ahead. */
void sis_tilt_apply(struct sis_player_rec *rec)
{
    const int8_t sub_x = (int8_t)(uint8_t)sis_sub_x;
    const int8_t sub_y = (int8_t)(uint8_t)sis_sub_y;
    const int8_t inv_y = (int8_t)(7 - sub_y);
    const int8_t inv_x = (int8_t)(7 - sub_x);
    int32_t vx = (int32_t)rec->vel_x.all;
    int32_t vy = (int32_t)rec->vel_y.all;
    int16_t d_sx;
    int16_t d_iy;
    int16_t d_ix;
    int16_t d_sy;

    /* $170A6-$170E2, all four before any gate.
     *
     * THE ROM READS PAST THE TABLE AND THROWS THE ANSWER AWAY. A
     * sub-tile byte runs 0 to 7 and sis_tilttab holds five words, so
     * $170A6 can read three entries beyond it, into sis_acidlevtab;
     * every use below is gated on that same index being under 4, so
     * nothing it fetched past index 3 is ever added to a velocity.
     *
     * READ UNDER THE SAME GATE, THEN, rather than indexed past the end:
     * one read each, as the ROM has it, and the zero an out-of-range
     * index leaves behind is a value no branch below can consume. An
     * array of eight here would be the acid table's first words wearing
     * this table's name.
     *
     * AND THE GATE BOUNDS THE INDEX ONLY ABOVE. The sub-tile byte is
     * read SIGNED, so $88 is -120 and `under 4` lets it through: the ROM
     * then reads 240 bytes BELOW the table. A sub-tile is 0 to 7 in
     * play, so no such index arises in the game, and the lower bound
     * here is what keeps a test that feeds $88 - to pin down $17092's
     * byte arithmetic - from indexing outside the array.
     *
     * THE OUT-OF-RANGE VALUE IS NOT DISCARDED, and a first version of
     * this comment said it was. diff_1706c's wide8x0 vector disproved
     * it: a sub-tile of 8 makes the complement -1, the dir gate opens
     * because -1 is under 4, and the board adds the word at $23D3E -
     * the second half of sis_timercol, $1913. The row's eight
     * out-of-range vectors were retired for this, because the indices
     * they reach run from -128 to +3 and cross five declarations, so
     * they pinned Atari's data order rather than this routine, and our
     * .rodata order is the linker's to choose.
     *
     * SO OUR PORT DIVERGES OUT OF RANGE, deliberately: zero where the
     * board hands back a neighbor's bytes. In range it agrees, which
     * is every index the game can produce.
     */
    d_sx = 0;
    d_iy = 0;
    d_ix = 0;
    d_sy = 0;
    if (sub_x >= 0 && sub_x < 4) {
        d_sx = sis_tilttab[sub_x];
    }
    if (inv_y >= 0 && inv_y < 4) {
        d_iy = (int16_t)-sis_tilttab[inv_y];
    }
    if (inv_x >= 0 && inv_x < 4) {
        d_ix = (int16_t)-sis_tilttab[inv_x];
    }
    if (sub_y >= 0 && sub_y < 4) {
        d_sy = sis_tilttab[sub_y];
    }

    /* $170E6-$1710C. */
    if (sis_dir0 != 0u && (int8_t)sis_dir0 < 3 && sub_x < 4
        && sis_height0 > 0) {
        vx += (int32_t)d_sx;
    }

    /* $1710E-$17134. */
    if (sis_dir1 != 0u && (int8_t)sis_dir1 < 3 && inv_y < 4
        && sis_height1 > 0) {
        vy += (int32_t)d_iy;
    }

    /* $17136-$1715C. */
    if (sis_dir2 != 0u && (int8_t)sis_dir2 < 3 && inv_x < 4
        && sis_height2 > 0) {
        vx += (int32_t)d_ix;
    }

    /* $1715E-$17184. */
    if (sis_dir3 != 0u && (int8_t)sis_dir3 < 3 && sub_y < 4
        && sis_height3 > 0) {
        vy += (int32_t)d_sy;
    }

    /* $17186-$171B4, the four corners. Each adds BOTH deltas its two
     * edges carry, and the height it reads is the first edge's. */
    if ((sis_supmask & 1u) != 0u && sub_x < 4 && inv_y < 4
        && sis_height0 > 0) {
        vx += (int32_t)d_sx;
        vy += (int32_t)d_iy;
    }
    if ((sis_supmask & 2u) != 0u && inv_y < 4 && inv_x < 4
        && sis_height1 > 0) {
        vy += (int32_t)d_iy;
        vx += (int32_t)d_ix;
    }
    if ((sis_supmask & 4u) != 0u && inv_x < 4 && sub_y < 4
        && sis_height2 > 0) {
        vx += (int32_t)d_ix;
        vy += (int32_t)d_sy;
    }
    if ((sis_supmask & 8u) != 0u && sub_y < 4 && sub_x < 4
        && sis_height3 > 0) {
        vy += (int32_t)d_sy;
        vx += (int32_t)d_sx;
    }

    /* $171B6-$171BC. */
    rec->vel_x.all = (uint32_t)vx;
    rec->vel_y.all = (uint32_t)vy;
}
