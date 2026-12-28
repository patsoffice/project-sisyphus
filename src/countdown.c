/* $28C38, the bonus countdown's tick.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "countdown.h"

#include <stdint.h>

#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "text.h"     /* sis_timer_show, $286EE */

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

/* WHICH PALETTE WORD A PLAYER'S CLOCK OWNS. $28AF2 and $28AFC write
 * $B0001E and $B00016 directly, which are palette words 15 and 11: the
 * two destinations pulse_fast walks, named as such in players.h. The
 * routine sets that cursor to $FF, which is OFF, and then paints the
 * word itself, so it is taking the pulse over rather than stepping it. */
static void pulse_seize(const struct sis_player_rec *rec)
{
    if (rec->index != 0u) {
        at_put16(SIS_PALETTE_ADDR + 0x1Eu, 0xAF00u);
    } else {
        at_put16(SIS_PALETTE_ADDR + 0x16u, 0xF00Fu);
    }
}

/* Stop a clock dead: no seconds, no part of a second, and the sixths
 * byte at the value $28C3E tests for before it decrements anything.
 * $28AD6 and $28BA0 are the same four stores. */
static void timer_stop(struct sis_timer *t)
{
    t->tenths = 0;
    t->secs = 0;
    t->sixths = -1;
}

/* $28A96, tagged for tools/audit.py (FUN_00028a96).
 *
 * EVERY CLOCK IN THE GAME, ONCE A FRAME, from $2881E inside $28788's
 * per-frame service: each player's own and then the global one at
 * sis_countdown. A tick that moves the seconds is announced through
 * $286EE, which formats the word and places it on screen.
 *
 * THE SECOND LOOP WRITES THROUGH A STALE POINTER AND THAT IS ATARI'S.
 * $28AAE loads A3 with the current slot's timer at the top of the FIRST
 * loop; the second loop never loads it and $28BA2, $28BA8 and $28BAA
 * store through it anyway. So a slot whose clock reads zero there has
 * its status set and the LAST SLOT'S timer cleared, whichever slot it
 * was. It is reproduced rather than corrected: `last` is the register,
 * and a port that cleared the right timer would disagree with the board
 * on any two-player game that reaches this arm.
 *
 * MODE 8 SKIPS THE TICK ENTIRELY and announces anyway, which is the one
 * path through the first loop that calls $286EE without asking $28C38
 * anything. */
void sis_countdown_service(void)
{
    struct sis_player_rec *rec = &sis_slots[0];
    struct sis_timer *last = &sis_slots[0].timer;
    int8_t i = 0;
    int8_t expired = 0;

    while ((int16_t)i != (int16_t)sis_nslots) {
        int announce = 0;

        last = &rec->timer;

        if (rec->mode == 8u) {
            announce = 1;
        } else {
            const int32_t r = sis_timer_tick(&rec->timer);

            if ((r & 1) != 0) {
                rec->status = 2;
                expired = 1;
                timer_stop(&rec->timer);
                rec->pulse_fast = 0xFF;
                pulse_seize(rec);
            }

            if ((r & 2) != 0) {
                announce = 1;

                /* $28B0C and $28B18 are two compares and three
                 * outcomes: four seconds turns the pulse back on, more
                 * than five takes it over again, and five exactly does
                 * neither. All three announce. */
                if (rec->timer.secs == 4) {
                    rec->pulse_fast = 0;
                } else if (rec->timer.secs > 5) {
                    rec->pulse_fast = 0xFF;
                    pulse_seize(rec);
                }
            }
        }

        if (announce) {
            sis_timer_show(&rec->timer,
                          (int32_t)(int16_t)sis_nslots + (int32_t)i - 1);
        }

        rec++;
        i++;
    }

    if (expired) {
        sis_master = 4;
        rec = &sis_slots[0];
        i = 0;

        while ((int16_t)i != (int16_t)sis_nslots) {
            if (rec->status == 1u && rec->mode != 6u) {
                if (rec->timer.secs == 0) {
                    rec->status = 2;
                    timer_stop(last);   /* NOT rec->timer: see above */
                } else if (rec->timer.secs < 5) {
                    /* A clock under five seconds is GIVEN five, which
                     * is the one place this routine winds one up. */
                    rec->timer.secs = 5;
                    sis_timer_show(&rec->timer,
                                  (int32_t)(int16_t)sis_nslots
                                      + (int32_t)i - 1);
                }
            }

            rec++;
            i++;
        }
    }

    {
        const int32_t r = sis_timer_tick(&sis_countdown);

        if ((r & 1) != 0) {
            sis_countdown.sixths = -1;
        }

        /* $28C14 and $28C1C: under eleven seconds, and only while the
         * state machine is in 2. The global clock's announcement takes
         * selector 3 where a slot's takes one or two. */
        if ((r & 2) != 0 && sis_countdown.secs < 11 && sis_master == 2) {
            sis_timer_show(&sis_countdown, 3);
        }
    }
}
