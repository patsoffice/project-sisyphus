/* The animation script stepper: $25FC2.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "anim.h"

#include "cpuops.h"
#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "setup.h"
#include "sndcue.h"

/* Which of the two player slots a record is, or neither. $26112 and
 * $2613A ask the same question twice with the same two `cmpa.l`, once to
 * decide whether to clear an orientation word and once to pick the type
 * byte for the display list. */
static int sis_anim_is_slot(const struct sis_player_rec *rec)
{
    return rec == &sis_slots[0] || rec == &sis_slots[1];
}

/* $25FC2, tagged for tools/audit.py (FUN_00025fc2).
 *
 * ONE CALL IS ONE TICK OF ONE RECORD'S ANIMATION. The record holds the
 * script pointer, how many calls each frame is held for, and how many
 * that frame has had; this adds one and steps the script when the hold
 * is up. Everything else is what happens at the end of a script.
 *
 * THE FIRST BLOCK IS NOT PART OF THE STEP. $25FD6 through $26016 run
 * before the tick and on their own condition: a mode 2 record whose
 * script pointer is inside sis_anim_break PAST frame 9 advances its
 * second pointer, every call, regardless of the rate. The counter at
 * +$66 is incremented and tested against one and cleared, which is a
 * counter that is always one, so the effect is unconditional: it is
 * written this way because something else can leave +$66 set.
 *
 * THE BRACKET IS EXCLUSIVE AT BOTH ENDS AND UNSIGNED. $25FE4 is `bcc`
 * and $25FF2 is `bls` on long compares, so the pointer must be strictly
 * inside, and the frame test at $26004 is `bge` against 9 on a WORD, so
 * frame 9 itself is not past it.
 *
 * WHAT THE LOW BOUND IS FOR IS THE WRAP. $25FFA subtracts the base and
 * $25FFC shifts the result right LOGICALLY, so a pointer below the base
 * does not read as a negative frame: it reads as the low word of a
 * large positive one, and some of those are past 9. Group B8 pins one.
 * Writing the bound as `>=` instead of `>` is equivalent and stays so,
 * the one value they disagree on being the base itself, where the frame
 * number is zero and the arm is shut by the frame test. That break was
 * written, run and accepted on purpose.
 *
 * FRAME 9 EXACTLY IS A SEPARATE ARM, after the step. $2604A tests the
 * new frame number for equality, points the second pointer at
 * sis_anim_aux, clears its counter, sets +$67 and fires sound $5F.
 *
 * THE END OF A SCRIPT DISPATCHES ON MODE, and the three arms do not
 * share a shape:
 *
 * - mode 1 or 5 picks a script by +$56 against 6, and does nothing
 *   else: the record keeps running on the new script.
 * - mode 2 is a THREE STAGE SEQUENCE kept in +$56. Stage 0 arms the
 *   short script and becomes stage 1; stage 1 calls $15884 and hands
 *   the record to sub-op 2; anything else ends the animation, and that
 *   last arm splits again on the status byte.
 * - any other mode sets +$57 to $65 and hands the record to sub-op 4,
 *   which is also what mode 2's last arm does when the status is not 2.
 *
 * THE ORIENTATION WORD IS CLEARED FOR A PLAYER ONLY. $26114 compares
 * the record against both slots, so a record of this shape that is not
 * a slot keeps its +$A4, and the display list is told type 2 for it
 * instead of type 1.
 *
 * ONE READ IS DEAD AND IS LEFT OUT. $2604C is `move.w (0x20,A2),D0w`
 * into a register overwritten four instructions later without being
 * used: the compiler's, not the program's. It is named here because a
 * reads comparison can see it even though nothing else can. */
void sis_anim_step(struct sis_player_rec *rec)
{
    /* $25FD6-$26016. */
    /* POINTER ARITHMETIC COUNTS ENTRIES. The ROM's `lsr.l #2` divided a
     * byte difference by four to get the index, and its $80 was 32
     * entries of four bytes; subtracting one frame pointer from another
     * gives that index directly. */
    if (rec->mode == 2
        && rec->script_5A > sis_anim_break
        && rec->script_5A < sis_anim_break + 0x20
        && rec->script_5A - sis_anim_break > 9) {
        rec->anim_aux_tick = (uint8_t)(rec->anim_aux_tick + 1);
        if (rec->anim_aux_tick == 1) {
            rec->anim_aux_tick = 0;
            rec->anim_aux++;
        }
    }

    /* $2601A. */
    rec->anim_tick = (uint8_t)(rec->anim_tick + 1);
    if ((int8_t)rec->anim_rate > (int8_t)rec->anim_tick) {
        return;
    }

    rec->anim_tick = 0;
    rec->script_5A++;

    /* $26032. */
    if (rec->mode == 2 && rec->script_5A - sis_anim_break == 9) {
        rec->anim_aux = sis_anim_aux;
        rec->anim_aux_tick = 0;
        rec->effect_on = 1;
        sis_sound_request(0x5F);
    }

    /* $26070. The script ends on a long of all ones. */
    if (*rec->script_5A != SIS_FRAME_END) {
        return;
    }

    if (rec->mode == 1 || rec->mode == 5) {
        rec->anim_tick = 0;
        rec->anim_rate = 2;
        rec->script_5A = (int8_t)rec->drag > 6 ? sis_anim_long
                                              : sis_anim_short;
        return;
    }

    if (rec->mode != 2) {
        rec->countdown = 0x65;
        sis_rspawn(rec, 4);
        return;
    }

    if (rec->drag == 0) {
        rec->anim_tick = 0;
        rec->anim_rate = 2;
        rec->script_5A = sis_anim_short;
        rec->drag = 1;
        return;
    }

    if (rec->drag == 1) {
        sis_15884();
        sis_rspawn(rec, 2);
        return;
    }

    rec->effect_on = 0;
    if (sis_anim_is_slot(rec)) {
        rec->ori[0].code = 0;
    }

    if (rec->status != 2) {
        rec->countdown = 0x65;
        sis_rspawn(rec, 4);
        return;
    }

    rec->status = 0;
    sis_mob_remove(sis_anim_is_slot(rec) ? 1 : 2,
                   (int32_t)(int16_t)(int8_t)rec->index);
}
