/* The triplet filler on the host: which triplet a number names.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT A HOST TEST CAN SAY HERE that the board differential cannot: the
 * routine reads four generated tables, and this links the real ones. So
 * these groups are about the INDEX ARITHMETIC rather than the values:
 * which triplet of sis_rlinks a number names, how many triplets it
 * fills, and that a terminator stops the walk. The words themselves are
 * the board's business, compared against the ROM in
 * tests/phosphor/diff_1d06a.rhai.
 *
 * EVERY EXPECTED INDEX IS COMPUTED FROM THE DISASSEMBLY, not read off
 * the port: $1D0B0's `asr.w #2` and $1D0B6's `mulu.w #3` are what make
 * the destination, and $1D09A..$1D0A2 are what make the group.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rlink.h"

#include "recmap.h"
#include "romdata.h"

#define FILL 0x5A5Au
#define WINDOW 80u

static void fill_window(void)
{
    unsigned i;

    for (i = 0u; i < WINDOW; i++) {
        sis_rlinks[i] = (uint16_t)FILL;
    }
}

/* How many words of the window are not the sentinel, and where the
 * first of them is. A routine that wrote the right count in the wrong
 * place moves `first` and leaves the count alone, so the two answers
 * fail separately.
 *
 * IT IS NEVER CALLED INSIDE AN assert. It writes through its argument,
 * so under NDEBUG the call would disappear along with the assert and
 * every later group would read a stale `first`. */
static unsigned touched(unsigned *first)
{
    unsigned i;
    unsigned n = 0u;

    *first = WINDOW;
    for (i = 0u; i < WINDOW; i++) {
        if (sis_rlinks[i] != (uint16_t)FILL) {
            if (*first == WINDOW) {
                *first = i;
            }
            n++;
        }
    }
    return n;
}

int main(void)
{
    unsigned first;
    unsigned n;

    /* A: THE REMAP PATH. An argument of 0 is remapped to 0, so the
     * destination is triplet 0 and the opcode run starts at its first
     * byte, which is four zeros: twelve words from word 0. */
    fill_window();
    sis_rlink_fill(0);
    n = touched(&first);
    assert(n == 12u);
    assert(first == 0u);

    /* A2: and 11 is remapped to 5, whose shift is 1, so the triplet is
     * 1 and the word is 3. The same twelve words, three further on. */
    fill_window();
    sis_rlink_fill(11);
    n = touched(&first);
    assert(n == 12u);
    assert(first == 3u);

    /* B: THE SUBTRACT PATH. Thirteen is the first argument past the
     * remap: six comes off, giving 7, whose shift is also 1. So 11 and
     * 13 land on the same triplet by two different routes. */
    fill_window();
    sis_rlink_fill(13);
    n = touched(&first);
    assert(n == 12u);
    assert(first == 3u);

    /* B2: AND THE DESTINATION IS THREE WORDS PER TRIPLET, not one.
     * Twenty-one becomes 15, whose shift is 3, so the word is 9. A port
     * that dropped $1D0B6's `mulu.w #3` would start at word 3. */
    fill_window();
    sis_rlink_fill(21);
    n = touched(&first);
    (void)n;
    assert(first == 9u);

    /* C: THE ARM THAT RETURNS. Opcode 4 sits at index 21 of the run,
     * which an argument of 90 reaches: three words and no more, where
     * every case above writes twelve. */
    fill_window();
    sis_rlink_fill(90);
    n = touched(&first);
    assert(n == 3u);
    assert(first == 63u);

    /* C2: A TERMINATOR WRITES NOTHING AT ALL. Index 22 is the first of
     * the eight $FF bytes, which an argument of 94 reaches. The whole
     * window must still be the sentinel: this is the group that fails
     * if the negative test is dropped or moved below the body. */
    fill_window();
    sis_rlink_fill(94);
    n = touched(&first);
    assert(n == 0u);

    /* D: THE SELECTOR GROUP IS ROTATED BY SEVEN. Arguments of 0 and 3
     * are remapped to 0 and 1, which share a destination and an opcode
     * run and differ only in group: `(0 - 7) & 3` is 1 and
     * `(1 - 7) & 3` is 2. So the two calls write the SAME twelve places
     * with DIFFERENT words, and the first word is enough to say so. A
     * port indexing with `n & 3` picks groups 0 and 1 and gets both
     * wrong.
     *
     * THE GROUP NUMBERS BELOW ARE LITERALS FROM THE DISASSEMBLY and
     * that is what gives this group teeth. Asserting only that the two
     * calls differ is not enough: `n & 3` picks groups 0 and 1, which
     * also differ from each other, so that weaker form passed the break
     * it was written for. MEASURED.
     *
     * THEY ARE 8 AND 9 NOW, and they were 1 and 2: sis_rlink_sel used
     * to begin at the first reachable group and carries all eleven, so
     * every group number here is the ROM's own plus nothing. */
    fill_window();
    sis_rlink_fill(0);
    n = touched(&first);
    assert(n == 12u);
    assert(first == 0u);
    assert(sis_rlinks[0] == sis_rlink_word[2][sis_rlink_sel[8][0]]);
    assert(sis_rlinks[1] == sis_rlink_word[0][sis_rlink_sel[8][0]]);

    fill_window();
    sis_rlink_fill(3);
    n = touched(&first);
    assert(n == 12u);
    assert(first == 0u);
    assert(sis_rlinks[0] == sis_rlink_word[2][sis_rlink_sel[9][0]]);
    assert(sis_rlinks[1] == sis_rlink_word[0][sis_rlink_sel[9][0]]);

    /* E: WHY ONE BREAK IS INVISIBLE, said once where it can fail. The
     * remap's thirteenth entry is 6, which is exactly 12 - 6, so both
     * sides of $1D080's compare answer the same at the boundary and no
     * vector anywhere separates `>` from `>=`. If a later transcription
     * changes that entry, this fails and the note in rlink.c stops
     * being true at the same moment. */
    assert(sis_rlink_remap[12] == 6);
    assert(sis_rlink_remap[12] == 12 - 6);

    /* E2: AND THE OTHER ONE. Group C reaches the arm that returns, but
     * it cannot say that the arm returns: in every opcode run there is,
     * that arm is either the fourth step or is followed by a
     * terminator, so a `break` in its place writes nothing more. This
     * is the check that would start failing if a run ever put a live
     * opcode after the returning one, which is the only circumstance in
     * which the difference becomes visible. */
    {
        unsigned start;
        int found = 0;

        for (start = 0u; start + 1u < (unsigned)SIS_RLINK_OP_LIVE; start++) {
            if (sis_rlink_op[start] > 3 && sis_rlink_op[start + 1u] >= 0) {
                found = 1;
            }
        }
        assert(found == 0);
    }

    printf("test_rlink: ok\n");
    return 0;
}
