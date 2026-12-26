/* $1AC18, the trackball delta reader.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "trackball.h"

#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"

#ifndef __m68k__
uint8_t sis_ball_in[8];
unsigned sis_ball_reads;
#endif

/* THE PORT, READ ONCE, for the reason input.c's switch port is: the
 * value comes from outside the program, so the load must not be lifted
 * or folded. The host side answers from an array and counts the read. */
static uint8_t sis_ball_port(sis_ptr a)
{
#ifdef __m68k__
    return at_b_live(a);
#else
    sis_ball_reads++;
    return sis_ball_in[a - SIS_TRACKBALL_ADDR];
#endif
}

/* ONE AXIS'S ARITHMETIC, WHICH THE ROM WRITES OUT TWICE. $1AC34 and
 * $1AC86 are the same eighteen instructions over different literals, so
 * this is the routine's actual unit of work even though Atari's
 * compiler did not make it a function.
 *
 * IT TAKES VALUES AND RETURNS ONE, rather than pointers into the
 * record, because struct sis_player_rec carries a reverse storage order
 * for the host build and the address of such a member cannot be taken.
 * That constraint turned out to be an improvement: the arithmetic has
 * no reason to know where its inputs live.
 *
 * THE DELTA IS A BYTE SUBTRACTION, which wraps mod 256 and is read back
 * signed: that wrap is the whole reason for what follows. A ball turning
 * steadily gives a small delta; the counter rolling over $FF gives a
 * large one of the wrong sign.
 *
 * SO A LARGE DELTA WHOSE SIGN DISAGREES WITH THE LAST ONE IS A WRAP, and
 * the correction INVERTS: the reading is replaced by full scale in the
 * other direction, $7F for a negative delta and $80 for a positive one.
 * Reading those two the other way round is the obvious mistake and
 * nothing about the shape of the code reveals it, which is why the
 * differential has a vector for each.
 *
 * A LARGE DELTA WHOSE SIGN AGREES IS KEPT. $1AC5E exclusive-ors the new
 * delta with the stored one and tests only the sign of the result, so
 * agreement is the case that falls through unchanged: the ball really is
 * moving that fast.
 *
 * THE RANGE TEST IS EXCLUSIVE AT BOTH ENDS AND THAT IS THE ROM'S.
 * $1AC4A takes the correction path when the delta is GREATER than $60
 * and $1AC52 when it is LESS than -$60, so exactly $60 and exactly -$60
 * are kept and $61 and -$61 are corrected. */
static int8_t sis_ball_delta(uint8_t raw, uint8_t prev, int8_t last)
{
    int8_t d = (int8_t)(raw - prev);

    if (d > 0x60 || d < -0x60) {
        if (((last ^ d) & 0x80) != 0) {
            d = d < 0 ? (int8_t)0x7F : (int8_t)0x80;
        }
    }

    return d;
}

/* $1AC18, tagged for tools/audit.py (FUN_0001ac18).
 *
 * THE PORT STEPS BY FOUR AND ONLY THE ODD BYTES ARE READ: X at +$1 and
 * Y at +$3 of each player's four. The even two are not touched, which
 * the map's sis_trackball note records. Nothing on the board can show
 * this - $F20000 answers no debug write, so all four ports read 0 and
 * swapping the two offsets passes every vector the differential has.
 * test_trackball is where the four are told apart.
 *
 * THE RECORD WALKS BY $E2 while the port walks by 4, which is why the
 * player index exists at all rather than one pointer serving both.
 *
 * THE SAMPLE IS STORED AFTER THE DELTA IS SETTLED, where $1AC46 stores
 * it before the range test. Nothing between the two reads it, so the
 * two orders leave the same bytes; this one keeps the arithmetic in one
 * function. */
void sis_trackball_sample(void)
{
    struct sis_player_rec *rec = &sis_slots[0];
    sis_ptr port = SIS_TRACKBALL_ADDR;
    int8_t p = 0;

    while (p != 2) {
        uint8_t raw = sis_ball_port(port + 1u);

        rec->ball_dx = sis_ball_delta(raw, rec->ball_px, rec->ball_dx);
        rec->ball_px = raw;

        raw = sis_ball_port(port + 3u);
        rec->ball_dy = sis_ball_delta(raw, rec->ball_py, rec->ball_dy);
        rec->ball_py = raw;

        port += 4u;
        rec++;
        p = (int8_t)(p + 1);
    }
}
