/* $28C38, the bonus countdown's tick.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "countdown.h"

/* $28C38, tagged for tools/audit.py (FUN_00028c38).
 *
 * ONE TICK OF A THREE-STAGE CLOCK. The +$4 prescaler is decremented
 * every call and reloaded with 5 when it goes negative, so it carries
 * once in six; the +$2 prescaler carries once in ten of those; and the
 * seconds word is decremented once per carry of that. Six times ten is
 * sixty, which at one call a frame is one second a word, and the word
 * is the bonus seconds the end-of-level score reads.
 *
 * $FF IS STOPPED, AND IT IS TESTED BEFORE ANYTHING MOVES. $28C3E
 * compares +$4 with -1 and returns 0 on a match, so a stopped clock is
 * not a clock counting 255 calls: nothing is decremented and nothing
 * is reported. setup.c seeds +$6E with $FF for exactly this, and
 * $28A96 writes $FF back to the global timer's +$4 when it expires.
 *
 * EVERY TEST IS SIGNED AND EVERY RELOAD IS AFTER THE FACT. The two
 * prescalers are decremented and THEN tested with `bge`, so a stage
 * reaching 0 still returns, and the carry happens on the call that
 * takes it to -1: a prescaler loaded with 5 is six calls, not five.
 * The reload values are 5 and 9 rather than 6 and 10 for that reason,
 * which is the off-by-one worth getting right here.
 *
 * THE TWO RESULT BITS ARE NOT SET IN THE SAME PLACE, AND THAT IS WHY
 * THE C SAYS 3 AND 2. $28C72 ors in 2 and is reached whenever the
 * seconds word was decremented; $28C6E ors in 1 and is reached only
 * when the word now reads -1, and it FALLS THROUGH to $28C72. So 1
 * never comes back without 2, and writing the two ors out as ors says
 * less than it looks: D1 is provably 0 at the first one, which
 * cppcheck reports, and a reader then has to prove the fall-through to
 * know that 1 alone is unreachable. The ternary states it.
 *
 * SO BIT 0 MEANS "THE CLOCK JUST EXPIRED" rather than "the clock is
 * expired": a timer sitting at -1 is not ticked again, because $28A96
 * writes $FF to its +$4 on the tick that got it there.
 *
 * AND IT IS CHEAPER, which was not why it was written that way. The
 * two ors through a zero-initialized local cost 213 cycles against the
 * ROM's 209; the ternary costs 195, because GCC keeps the answer in D0
 * and sets it once instead of clearing a byte, oring it twice and
 * extending it. 0.93x. */
int32_t sis_timer_tick(struct sis_timer *t)
{
    if (t->sixths == -1) {
        return 0;
    }

    t->sixths--;
    if (t->sixths >= 0) {
        return 0;
    }
    t->sixths = 5;

    t->tenths--;
    if (t->tenths >= 0) {
        return 0;
    }
    t->tenths = 9;

    t->secs--;

    return t->secs == -1 ? 3 : 2;
}
