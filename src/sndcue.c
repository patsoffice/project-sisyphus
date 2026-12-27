/* The sound requests: $158AC, the gate, and $15884, the pair above it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "sndcue.h"

#include "memmap.h"
#include "recmap.h"
#include "romcall.h"

/* $15884, tagged for tools/audit.py (FUN_00015884).
 *
 * TWO CUES, THE SECOND ONE CONDITIONAL. $3A always, then $3B unless the
 * level word at $400394 holds 2. Eighteen call sites reach it, from the
 * marble worker's destroy path to the attract and high-score screens,
 * and what the cues MEAN is not visible from this side of the board:
 * $158AC hands the number to the BIOS at $23C and the 6502 decides.
 * The port says what the 68010 says and no more.
 *
 * THE COMPARISON IS A WORD, and the register is the constant: $15892 is
 * `cmp.w ($400394).l,D0` with 2 in D0, so it is the LEVEL that is
 * tested against 2 rather than the other way round. The difference does
 * not show in the branch, both being equality, but it does show in what
 * the port reads: a byte test here would pass on level $102.
 */
void sis_15884(void)
{
    sis_sound_request(0x3A);
    if (sis_level != 2u) {
        sis_sound_request(0x3B);
    }
}

/* $158AC, tagged for tools/audit.py (FUN_000158ac).
 *
 * ONE GATE AND ONE FORWARD. If the suppression word at $4003B8 is set,
 * the cue is dropped; otherwise it goes to the driver through $23C.
 * Thirty-four ROM routines reach it and five of our ports do, which is
 * what made it worth taking before anything larger.
 *
 * THE WORD IS WHY THIS WAS WRONG ONCE. $158B0 is a `tst.w`, and the map
 * note records what a byte test cost: $100E0 arms the cell at 300 and
 * something counts it down, so every value from $FF down to 1 has a
 * zero high byte and a byte test plays a cue the board suppresses. The
 * cell is a word in recmap.h now rather than two bytes, so the type
 * carries that instead of a comment.
 *
 * A LONG IS PUSHED AND A BYTE IS READ. $158AC's own read is
 * `move.b (0x7,SP)`, the last byte of the pushed long, and $158BC then
 * sign-extends it twice on the way back out to $23C: a cue of $80 or
 * above reaches the driver as $FF80. The casts here are that pair of
 * `ext` instructions and not decoration.
 *
 * IT ANSWERS, AND THE PORT WAS VOID UNTIL $117B2 ARRIVED. The note
 * here used to say the answer was discarded by every one of the
 * thirty-four callers, which was wrong: the main loop's coin path at
 * $1185A does `tst.l D0` on it and arms the attract countdown at 4
 * when it is set. $158B8's `moveq #0,D0` is the suppressed path's
 * answer and $23C's own is the other, which is 1 when the latch took
 * the word and 0 when the driver stayed busy for 255 tries.
 *
 * THE SHIM RETURNED VOID WHILE ATARI'S $117B2 READ D0, so until this
 * changed the coin path branched on whatever the port happened to
 * leave in the register. No gate could see it: the ab row compares
 * the cells a routine writes and `answer: false` says not to look at
 * D0 at all.
 */
int32_t sis_sound_request(int32_t cue)
{
    if (sis_snd_disable != 0u) {
        return 0;
    }

    return sis_rom_23c((int32_t)(int16_t)(int8_t)cue);
}

/* $288F8, tagged for tools/audit.py (FUN_000288f8).
 *
 * ONE OF THREE CUES BY WHERE A COUNT STANDS. Eighteen instructions and
 * no state of its own: 24 and over asks for $67, 12 through 23 for
 * $65, and anything below for $61. The thresholds are two units and
 * one of the twelfths the map's note for sis_snd_timer works out, so
 * the three cues are a count at two units, at one, and spent.
 *
 * SIGNED, AND THE ROM SAYS SO TWICE. $288FA and $28914 both compare
 * with `cmp.w` against a literal in a data register, and both branch
 * on `bgt`, so a negative count takes the last arm. Group F3 stages
 * one; nothing in the game has been seen to.
 *
 * THE COMPARISON IS THE OTHER WAY ROUND FROM THE C. `moveq #$18,D0`
 * then `cmp.w timer,D0` computes 24 minus the count, so `bgt` leaves
 * the first arm when 24 is GREATER, which is the count being under 24.
 * Reading it as `count > 24` moves both boundaries by one, and the
 * group pairs at 24/23 and 12/11 are what catch that.
 *
 * WHY IT WAS BACKED OUT ONCE. Atari's copy writes no work RAM at all:
 * the cue goes to $FE0000, which is write-only hardware, and the
 * witness-sharing test in tests/phosphor/routines.rhai turned it down
 * for having nothing to compare. check-effects can name that latch
 * with `also`, which is the gate that did not exist then. */
void sis_288f8(void)
{
    int16_t count = (int16_t)sis_snd_timer;

    if (count >= 24) {
        sis_sound_request(0x67);
    } else if (count >= 12) {
        sis_sound_request(0x65);
    } else {
        sis_sound_request(0x61);
    }
}
