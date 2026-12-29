/* $144E4: the band the course scroll has just crossed, announced.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See scroll.h for why this is its own file.
 */

#include "acid.h"
#include "scroll.h"

#include "actor.h"
#include "drive.h"
#include "level.h"
#include "marble.h"
#include "membus.h"
#include "mini.h"
#include "palette.h"
#include "recmap.h"
#include "memmap.h"
#include "romcall.h"

/* A closed band, which is what the four level-4 arms test and what the
 * ROM spells as a `blt` past a `ble`: $145C2 and $145CA for one end of
 * the mini arena, $14602 and $1460A for the planter's. */
static int in_band(int8_t v, int8_t lo, int8_t hi)
{
    return v >= lo && v <= hi;
}

/* $144E4, tagged for tools/audit.py (FUN_000144e4).
 *
 * BOTH POSITIONS ARE READ AS WORDS AND THE BANDS ARE BYTES. $144E8 and
 * $144EC take `move.w` off the frame and sign-extend; $14500's `asr.l
 * #4` then divides the distance from the level's origin, and $14502
 * keeps only the LOW BYTE of that. A course wide enough to carry a band
 * index past 127 would wrap here, and the ROM wraps with it.
 *
 * THE ORIGIN IS READ TWICE BY THE ROM AND ONCE HERE. $144F2 and $14508
 * both do `movea.l ($400474),A0; move.w ($10,A0),D1w`, with nothing
 * between them that writes either. The two reads can differ only if an
 * interrupt swapped the level header mid-routine, which would be a
 * larger problem than this arithmetic.
 *
 * NOTHING HAPPENS WHEN THE BAND DID NOT CHANGE. $1451A compares the two
 * bytes and $1451C leaves, which is why $12DFA is never entered with
 * its two arguments equal.
 *
 * AND NOTHING WOULD HAPPEN WITHOUT IT EITHER. A teeth run dropped the
 * early return and diff_144e4 passed, so the D14 group was added to ask
 * the question where a crossing does act, at band $40 on level 3, and
 * it passed too. All five things this tells are themselves crossing
 * tests: each walks its list asking whether the OLD band was outside an
 * entry's span and the new one on its end, which two equal bands can
 * never satisfy. The return is kept because it is the ROM's and saves
 * four calls' worth of walking, not because an effect depends on it. */
void sis_scroll_cross(int32_t from, int32_t to)
{
    const int16_t origin = (int16_t)rd_be16(sis_lvlrec->origin);
    const int8_t was = (int8_t)(((int32_t)(int16_t)from - origin) >> 4);
    const int8_t now = (int8_t)(((int32_t)(int16_t)to - origin) >> 4);

    if (was == now) {
        return;
    }

    /* FOUR CALLS, ONE STACK CLEANUP. $14580's `lea ($20,SP),SP` pops
     * all eight pushed longs after the fourth, so the arguments stack
     * up rather than being popped per call. That is a calling
     * convention and not an order this has to reproduce; what it does
     * have to reproduce is that all four run before any level gate. */
    sis_marble_spawn(was, now);
    sis_actor_spawn(was, now);
    sis_acid_cross(was, now);
    sis_drive_scroll(was, now);

    /* LEVEL 3 CHANGES PALETTE SETS AT BAND $29, one set each way.
     * $14586 and $1459E are the two directions, and they are tested
     * against the level word, not against a flag the level set. */
    if (sis_level == 3) {
        if (was < 0x29 && now >= 0x29) {
            sis_palette_push(9);
        }
        if (was >= 0x29 && now < 0x29) {
            sis_palette_push(8);
        }
    }

    if (sis_level != 4) {
        return;
    }

    /* LEVEL 4 HAS TWO ARENAS WITH DIFFERENT ENDS. Entering $1D..$38
     * fills the mini arena and leaving it clears the arena out;
     * entering $03..$1B opens the planter's gate and leaving shuts it.
     * The two spans do not touch: $1B and $1D leave band $1C between
     * them, so a crossing can shut the gate without filling the arena
     * and the four arms are four independent tests. */
    if (!in_band(was, 0x1D, 0x38) && in_band(now, 0x1D, 0x38)) {
        sis_mini_spawn();
    }
    if (in_band(was, 0x1D, 0x38) && !in_band(now, 0x1D, 0x38)) {
        sis_mini_clear();
    }
    if (!in_band(was, 3, 0x1B) && in_band(now, 3, 0x1B)) {
        sis_planter_gate[0] = 1;
    }
    if (in_band(was, 3, 0x1B) && !in_band(now, 3, 0x1B)) {
        sis_planter_gate[0] = 0;
    }
}
