#include "sequence.h"

#include "cpuops.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"

/* $15460, tagged for tools/audit.py (FUN_00015460).
 *
 * PICK THE SEQUENCE THE MODE CALLS FOR, AND START IT. Every arm of
 * $15148 ends here and three of them do nothing else, which is why this
 * is the tail of the state machine rather than a seventh arm of it.
 *
 * THE MODE IS RANGE CHECKED AND NOT MASKED. $15472 and $1547E reject
 * anything below 0 or above 6 outright, both jumping to the common tail:
 * a record with a mode of 7 still has its cursor reset and its tick
 * cleared, it just keeps whichever sequence it had. $15492 is a real
 * `jmp` through a word table at $1549A, so there is no fall-through
 * between arms either.
 *
 * THE COMMON TAIL IS THREE THINGS, run whatever the mode. The cursor is
 * set to the sequence's start, the tick is cleared, and the rate becomes
 * 2 for modes 0 and 4 and 1 for everything else. $1564C tests for zero
 * and $15654 compares against 4, so those two modes share a rate and are
 * not otherwise related.
 *
 * MODES 0 AND 3 STEER TOWARD THE PATH'S NEXT STOP, which is the only arm
 * that reads anything outside the record: the stop's two signed bytes
 * through +$4A. The actor's own cell comes from shifting each position
 * down nineteen, and the step is a whole eight cells on whichever axis
 * is not yet aligned.
 *
 * WHICH AXIS IS TRIED FIRST DEPENDS ON vel_x. $154D2 is `tst.l` on it:
 * at rest the x axis is settled before the y, and once moving the y axis
 * is settled first. The two arms are otherwise identical, and a port
 * that tried one order always would still agree on every record whose
 * target is aligned on one axis.
 *
 * THE SEQUENCE THEN COMES FROM THE STEP AND NOT FROM THE DISTANCE: y
 * wins when both axes want to move, and the rest sequence is reached
 * only when neither does.
 *
 * MODE 2 IS THE ONE ARM THAT READS WHAT IS ALREADY THERE. If the home is
 * already its own sequence it does nothing at all; if the cursor sits at
 * home it plants the sequence and steps forward; and otherwise it only
 * chooses a direction, stepping BACK while the cursor is within four
 * entries of home and forward beyond that. The step is the only thing
 * that arm writes in the third case, the tail resetting the cursor
 * regardless.
 *
 * MODE 4 FACES THE WAY THE RECORD WAS KNOCKED, from the velocity copy at
 * +$1C that $14E92 saved at the catch: by then $25E7C has damped the
 * live velocity to zero and the copy is all that is left. Larger
 * magnitude wins the axis and its sign picks the sequence, with the tie
 * going to y, since $155E2's `cmp.l` is followed by `ble`.
 *
 * THE X ARM'S SIGN TEST CANNOT BE WRONG, which is worth saying because
 * no vector can check it: reaching that arm needs ay BELOW ax, so ax is
 * over zero, so the copy's x is not zero and `> 0` and `>= 0` agree
 * there. The y arm's test is reachable at zero and both its breaks are
 * caught. MEASURED, not assumed: 23 of 24 breaks fail the row and the
 * twenty-fourth is this one. */
void sis_actor_sequence(struct sis_actor_rec *rec)
{
    if (rec->mode > 6u) {
        rec->anim = rec->anim_home;
        rec->tick = 0u;
        rec->rate = 1u;
        return;
    }

    switch (rec->mode) {
    case 0:
    case 3: {
        const struct sis_waypoint *stop =
            (const struct sis_waypoint *)SIS_AT(rec->path_at);
        int16_t cell_x = (int16_t)((int32_t)rec->pos_x.all
                                   >> SIS_ACTOR_CELL_SHIFT);
        int16_t cell_y = (int16_t)((int32_t)rec->pos_y.all
                                   >> SIS_ACTOR_CELL_SHIFT);
        int16_t want_x = (int16_t)(int8_t)stop->cell_x;
        int16_t want_y = (int16_t)(int8_t)stop->cell_y;
        int8_t step_x = 0;
        int8_t step_y = 0;

        if (rec->vel_x.all == 0u) {
            if (cell_x > want_x) {
                step_x = -SIS_ACTOR_CHASE_STEP;
            } else if (cell_x < want_x) {
                step_x = SIS_ACTOR_CHASE_STEP;
            } else if (cell_y > want_y) {
                step_y = -SIS_ACTOR_CHASE_STEP;
            } else if (cell_y < want_y) {
                step_y = SIS_ACTOR_CHASE_STEP;
            }
        } else {
            if (cell_y > want_y) {
                step_y = -SIS_ACTOR_CHASE_STEP;
            } else if (cell_y < want_y) {
                step_y = SIS_ACTOR_CHASE_STEP;
            } else if (cell_x > want_x) {
                step_x = -SIS_ACTOR_CHASE_STEP;
            } else if (cell_x < want_x) {
                step_x = SIS_ACTOR_CHASE_STEP;
            }
        }

        if (step_y > 0) {
            rec->anim_home = SIS_OFF(sis_anim_y_pos);
        } else if (step_y < 0) {
            rec->anim_home = SIS_OFF(sis_anim_y_neg);
        } else if (step_x > 0) {
            rec->anim_home = SIS_OFF(sis_anim_x_pos);
        } else if (step_x < 0) {
            rec->anim_home = SIS_OFF(sis_anim_x_neg);
        } else {
            rec->anim_home = SIS_OFF(sis_anim_rest);
        }

        /* THE STEP GOES IN THE HIGH WORD, which is a `swap` in the ROM
         * and not a shift: $15514 sign-extends the byte to a word and
         * swaps it up, leaving the low half clear. Writing it as
         * `(int32_t)step << 16` says the same thing about every value
         * the byte can hold except that shifting a negative left is
         * undefined, and -8 is half of what it holds. */
        rec->vel_x.all = (uint32_t)(uint16_t)(int16_t)step_x << 16;
        rec->vel_y.all = (uint32_t)(uint16_t)(int16_t)step_y << 16;
        rec->step = 1;
        break;
    }
    case 1:
        rec->anim_home = SIS_OFF(sis_anim_mode1);
        rec->phase = 0u;
        rec->step = 1;
        break;
    case 2:
        if (rec->anim_home != SIS_OFF(sis_anim_mode2)) {
            if (rec->anim_home == rec->anim) {
                rec->anim_home = SIS_OFF(sis_anim_mode2);
                rec->step = 1;
            } else {
                int16_t into = (int16_t)(((int32_t)rec->anim
                                          - (int32_t)rec->anim_home) >> 2);

                rec->step = into < SIS_ACTOR_REWIND_WITHIN ? -1 : 1;
            }
        }
        break;
    case 4: {
        uint32_t ax = absl_l(rec->catch_vel_x.all);
        uint32_t ay = absl_l(rec->catch_vel_y.all);

        if (ay < ax) {
            rec->anim_home = (int32_t)rec->catch_vel_x.all > 0
                                 ? SIS_OFF(sis_anim_m4_x_pos)
                                 : SIS_OFF(sis_anim_m4_x_neg);
        } else {
            rec->anim_home = (int32_t)rec->catch_vel_y.all > 0
                                 ? SIS_OFF(sis_anim_m4_y_pos)
                                 : SIS_OFF(sis_anim_m4_y_neg);
        }
        rec->step = 1;
        break;
    }
    case 5:
        rec->anim_home = SIS_OFF(sis_anim_mode5);
        break;
    default:
        rec->anim_home = SIS_OFF(sis_anim_mode6);
        break;
    }

    rec->anim = rec->anim_home;
    rec->tick = 0u;
    rec->rate = (rec->mode == 0u || rec->mode == 4u) ? 2u : 1u;
}
