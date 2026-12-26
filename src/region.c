/* $13966: what fires when a marble enters a new region of a level.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See region.h for the event, the argument and why this is its own file.
 */

#include <stdint.h>

#include "region.h"

#include "enemy.h"
#include "mobrec.h"
#include "players.h"
#include "membus.h"
#include "recmap.h"
#include "romcall.h"
#include "script.h"
#include "sndcue.h"
#include "romdata.h"
#include "scriptdata.h"

/* $13966, tagged for tools/audit.py (FUN_00013966).
 *
 * ONE EVENT, NOT THREE JOBS. On level 4 it asks for one of two sounds;
 * on level 3, one of two others, and then it calls $186AC and walks the
 * drive records starting scripts. Those look like separate work until
 * the caller is read: $1365C only reaches here when the region byte
 * CHANGED, so everything below is one answer to one question, which is
 * what this region sets off when a marble arrives in it. Any other level
 * and it does nothing, which is most of the calls it gets.
 *
 * THE SAME FLAG BIT GUARDS A DIFFERENT CUE PER LEVEL. Bit 0 of
 * sis_snd_once covers sound $15 on level 4 and $0F on level 3, bit 1
 * covers $16 and $12. That is why the cell is one byte of flags rather
 * than one bit per sound: the bits are per level slot, and a level only
 * ever uses its own pair.
 *
 * THE TWO LEVEL TESTS ARE SEQUENTIAL AND NOT AN ELSE. $1397C tests 4 and
 * both of its arms branch to $139BE, which tests 3; the level word
 * cannot be both, so the shape is invisible in behavior and is written
 * the ROM's way here because the cycle gate can see it.
 */
void sis_region_entered(const struct sis_player_rec *rec)
{
    uint8_t attr = rec->region;
    uint8_t i;

    if (sis_level == 4) {
        if (attr == 0x05u && (sis_snd_once & 1u) == 0) {
            sis_sound_request(0x15);
            sis_snd_once |= 1u;
        } else if (attr == 0x06u && (sis_snd_once & 2u) == 0) {
            sis_sound_request(0x16);
            sis_snd_once |= 2u;
        }
    }

    if (sis_level != 3) {
        return;
    }

    if (attr == 0x14u && (sis_snd_once & 1u) == 0) {
        sis_sound_request(0x0F);
        sis_snd_once |= 1u;
    } else if ((attr == 0x07u || attr == 0x06u)
               && (sis_snd_once & 2u) == 0) {
        /* THE ONLY ARM THAT ARMS THE DELAY. $13A0C writes $3C here and
         * nothing else in the ROM arms this cell, so sound $13 a second
         * later is this cue's tail: $117B2 counts it down and fires. */
        sis_sound_request(0x12);
        sis_snd_once |= 2u;
        sis_snd_delay = 0x3C;
    }

    /* UNCONDITIONAL ON LEVEL 3, both arms above having converged at
     * $13A16, and it runs even when neither cue fired. */
    sis_enemy_arm();

    for (i = 0; i != SIS_DRIVEREC_COUNT; i++) {
        struct sis_drive_rec *d = &sis_driverec[i];

        /* THREE GATES, AND THE THIRD IS THE PAIRING. $13A3A compares the
         * record's spawn attribute against the marble's, so a drive
         * record only answers the marble it belongs to. */
        if (d->status != 1u || d->mode != 4u || d->region != attr) {
            continue;
        }

        /* TWO IFS AND NOT AN ELSE, because $13A46 falls through to the
         * second test rather than skipping it. A flavor cannot be both
         * $0B and $0D, so nothing observable turns on it; the shape is
         * the ROM's. */
        if (d->flavor == 0x0Bu) {
            d->script_pc = SIS_OFF(sis_script_scr0b);
        }
        if (d->flavor == 0x0Du) {
            d->script_pc = SIS_OFF(sis_script_scr0d);
        }

        /* THE INDEX IS SIGNED AND USUALLY LANDS OUTSIDE ATARI'S TABLE.
         * $13A64 and $13A66 sign-extend before the subtract, and every
         * attribute the board carries here is well below $1E, so the
         * long read is a module tag or a pointer from sis_respawntab
         * rather than a sound id. sis_sndcue folds the bias in so the
         * index stays inside an array; see romdata.h for the regions it
         * spans and why the table is total. */
        sis_sound_request((int32_t)sis_sndcue[(int32_t)(int8_t)attr
                                              + SIS_SNDCUE_BIAS]);
        sis_script_run(d);
    }
}
