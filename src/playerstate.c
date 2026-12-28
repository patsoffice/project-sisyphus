/* playerstate.c - $253EC, the player slot's per-tick state machine.
 *
 * $251DE walks the live slots once a frame and hands each to this
 * routine, which is an OSCILLATOR BLOCK followed by a twelve-arm
 * dispatch on the slot's mode byte. src/spawnpoint.c is the walker.
 *
 * The jump table is PC-relative at $254BA with word offsets, and
 * $25492 checks the bound signed on the low end, so a negative mode
 * returns without touching anything.
 *
 * THE OSCILLATOR IS NOT PART OF THE DISPATCH, and the five compares in
 * front of it are not a range: $25416 through $2543A test the mode
 * against 2, 4, $A, $B and 7 one at a time, and any match skips the
 * whole block. So does a clear gate at +$D8. What survives both steps
 * the marble's color pulse. */

#include "playerstate.h"

#include "anim.h"
#include "mobrec.h"
#include "orient.h"
#include "proximity.h"
#include "roll.h"
#include "romcall.h"
#include "romdata.h"
#include "score.h"
#include "screenpos.h"
#include "script.h"
#include "setup.h"
#include "sight.h"
#include "sndcue.h"
#include "speed.h"

/* $1F016, the table of pointers to drive records that case $A indexes
 * with the slot's class, and $400390, the master state word case 6
 * reads. memmap.h names the first and recmap.h types the second. */
#include "memmap.h"
#include "recmap.h"

/* THE TWO SCRIPTS CASE $A PICKS BETWEEN, which src/region.c also
 * writes from $138D4 and $138E6 for the same two flavors. The values
 * are repeated rather than shared because region.c's copies are
 * file-local there and this is the second reader, not a caller. */
#define PS_SCRIPT_B 0x1D752u
#define PS_SCRIPT_D 0x1D798u
#define PS_FLAVOR_B 0x0Bu

/* The mode values the oscillator refuses, in the order $25416 tests. */
static int osc_blocked(int16_t mode)
{
    return mode == 2 || mode == 4 || mode == 0x0A || mode == 0x0B
           || mode == 7;
}

/* $2543C through $2548A. Steps the column nudge by its own signed
 * step byte, bounces it between 2 and -22, and on every ODD value
 * advances the color pulse cursor; past 40 the cursor goes to $FF,
 * which is OFF, and the gate clears so none of this runs again. */
static void osc_step(struct sis_player_rec *rec)
{
    /* A BYTE ADD THAT WRAPS, and the wrap is the behavior: $25440 is
     * `add.b D0b,(0x68,A2)` with no widening on either side.
     *
     * THE uint8_t IS FOR DEFINEDNESS, NOT FOR THE ANSWER. Adding as
     * int8_t would promote to int, add, and truncate back to the same
     * value, so a teeth pass that widened this add could not fail; the
     * unsigned spelling is the one whose overflow C defines. */
    rec->col_bias = (int8_t)((uint8_t)rec->col_bias + rec->unk_69);

    if (rec->col_bias > 2) {
        rec->col_bias = 2;
        rec->unk_69 = (uint8_t)-1;
    } else if (rec->col_bias < -0x16) {
        rec->col_bias = -0x16;
        rec->unk_69 = 1;
    }

    /* $2546E is `btst.b #0`, so this asks whether the nudge is odd,
     * not whether it is positive. */
    if (((uint8_t)rec->col_bias & 1u) != 0) {
        rec->pulse_slow++;
        /* SIGNED, like every other compare in this block: $2547A is
         * `cmpi.b #0x28` followed by `ble`. */
        if ((int8_t)rec->pulse_slow > 0x28) {
            rec->pulse_slow = 0xFFu;
            rec->flag_d8 = 0;
        }
    }
}

/* $256FE. Case 0's second arm hands the slot to the eight-arm
 * animation at $216AA and lets case 8 walk it. */
static void start_anim(struct sis_player_rec *rec)
{
    rec->drag = 9;
    rec->countdown = 10;
    rec->unk_CB = 0;
    rec->mode = 8;
    rec->anim = 0x216AAu;
    rec->res_D0[0] = 0;
    sis_sound_request(0x53);
    rec->unk_D1 = 1;
}

/* $25768. Cases 1 and 5 both run the four roll calls and then test
 * the mode AGAIN, because one of those four can change it. */
static void roll_quad(struct sis_player_rec *rec)
{
    sis_anim_step(rec);
    sis_mark_footing(rec);
    sis_roll_accel(rec);
    sis_roll_frame(rec);
}

/* $25796 and $25806, the two arms' shared ending. */
static void roll_done(struct sis_player_rec *rec)
{
    sis_15884();
    rec->mode = 0;
    rec->script_5A = 0;
    sis_orient(rec);
}

/* $253EC, tagged for tools/audit.py (FUN_000253ec). */
void sis_player_step(struct sis_player_rec *rec)
{
    /* $25408 sign-extends the mode to a word before anything reads
     * it, and every later compare is against that word.
     *
     * THE SIGN IS UNOBSERVABLE THROUGH THE SWITCH and is here because
     * it is what the ROM does, not because a check proves it: an
     * unsigned reading sends $80 through $FF to 128 through 255, a
     * signed one to -128 through -1, and every one of those lands in
     * `default` either way. test_playerstate's Q vector says so rather
     * than claiming the cast. */
    const int16_t mode = (int16_t)(int8_t)rec->mode;

    if (rec->flag_d8 != 0 && !osc_blocked(mode)) {
        osc_step(rec);
    }

    switch (mode) {
    case 0:
        /* $254A0. The second arm wants a cue waiting, the SUPPORT
         * STATE clear, and a class that is either nothing at all or
         * one of two.
         *
         * +$36 AND NOT +$D8, which is the one place the two readings
         * of Ghidra's pointer arithmetic diverge: the oscillator's
         * gate above is `(param_1 + 0x36)` on an `undefined4 *`, so
         * $D8, where this is `((int)param_1 + 0x36)`, so $36. Writing
         * the gate here instead left arm 0 taking the mode-8
         * transition with a live support state, and diff_253ec's a3
         * vector is what said so. */
        if (rec->unk_CB != 0 && rec->support_state == 0
            && (rec->cls == 0 || rec->cls == 0x35 || rec->cls == 0x34)) {
            start_anim(rec);
        } else {
            sis_mark_footing(rec);
            sis_roll_accel(rec);
            sis_roll_frame(rec);
        }
        break;

    case 1:
        roll_quad(rec);
        if (rec->mode == 1) {
            if (rec->countdown != 0) {
                rec->countdown--;
            }
            /* $25784 is `cmp.b (0x56,A2),D0b` then `bge`, so the
             * countdown passing the drag value is what turns the
             * fall around. */
            if ((int8_t)rec->countdown < (int8_t)rec->drag) {
                rec->drag--;
                if (rec->drag == 0) {
                    roll_done(rec);
                }
            } else {
                rec->drag++;
            }
        }
        break;

    case 2:
        sis_anim_step(rec);
        sis_screen_track(rec, 1);
        if (rec->shadow != 0) {
            sis_gate(rec);
        }
        break;

    case 3:
        sis_screen_track(rec, 1);
        sis_orient(rec);
        sis_gate(rec);
        if (rec->cls != 0) {
            rec->unk_59--;
            if (rec->unk_59 == 0) {
                if (rec->cls == 0x12) {
                    sis_award(rec, 9);
                } else if (rec->cls == 0x13 || rec->cls == 0x14
                           || rec->cls == 0x20 || rec->cls == 0x22
                           || rec->cls == 0x25) {
                    sis_award(rec, 5);
                } else if (rec->cls == 0x0A) {
                    sis_sound_request(0x45);
                }
                rec->cls = 0;
                /* $255B6 and $255BA clear the two OLDER history
                 * entries and leave trail[0] alone. */
                rec->trail[2].all = 0;
                rec->trail[1].all = 0;
                rec->mode = 0;
            }
        }
        break;

    case 4: {
        /* THE ANSWER IS A WORD. $255D6 is `move.w D0w,D2w` and the
         * branch tests that word, so whatever $13ADE leaves in the
         * high half decides nothing. */
        int16_t done;

        sis_screen_track(rec, 1);
        done = (int16_t)sis_rom_13ade(rec);
        if (done != 0 || (int8_t)rec->countdown < 2) {
            if (sis_prox(rec, rec->pos_x.w.whole, rec->pos_y.w.whole,
                         0x70)
                != 0) {
                rec->countdown = 0x65;
                sis_rspawn(rec, 4);
                done = 0;
            }
            if (done != 0) {
                rec->vel_y.all = 0;
                rec->vel_x.all = 0;
                rec->mode = 0;
            }
        }
        break;
    }

    case 5:
        roll_quad(rec);
        if (rec->mode == 5) {
            if (rec->drag != 0) {
                rec->drag--;
            }
            if (rec->drag == 0) {
                roll_done(rec);
            }
        }
        break;

    case 6:
        /* $254D4 compares the MASTER STATE WORD, the same cell
         * $1101E dispatches on, so the chase script runs only in the
         * state that drives a live game. */
        if (sis_master == 1) {
            sis_roll_chase(rec);
        }
        sis_roll_frame(rec);
        rec->countdown--;
        if (rec->countdown == 0 && rec->status != 2) {
            rec->status = 3;
            rec->vel_y.all = 0;
            rec->vel_x.all = 0;
        }
        break;

    case 7:
        sis_mark_footing(rec);
        rec->shadow = 0;
        break;

    case 8:
        if (rec->drag != 0) {
            rec->drag--;
        }
        if (rec->drag == 0) {
            rec->drag = 9;
            rec->timer.secs = (int16_t)(rec->timer.secs + 1);
            rec->countdown--;
        }
        if (rec->countdown == 0) {
            rec->unk_D1 = 0;
            rec->mode = 0;
            sis_award(rec, 0x10);
        } else {
            rec->res_D0[0]++;
            if (rec->res_D0[0] == 2) {
                rec->res_D0[0] = 0;
                rec->anim += 4u;
            }
        }
        sis_screen_track(rec, 1);
        sis_orient(rec);
        sis_gate(rec);
        break;

    case 9:
        sis_rom_176d2(rec);
        sis_anim_step(rec);
        sis_screen_track(rec, 1);
        sis_gate(rec);
        break;

    case 0x0A:
        /* THE FULL LONG HERE, unlike case 4: $2564E is `tst.l D0`. */
        sis_screen_track(rec, 1);
        if (sis_rom_13d38(rec) != 0) {
            struct sis_drive_rec *const d = SIS_AS(
                struct sis_drive_rec,
                at_u32(SIS_DRIVETAB_ADDR + (uint32_t)(
                           (int32_t)(int8_t)rec->cls * 4)));

            d->script_pc = d->flavor == PS_FLAVOR_B ? PS_SCRIPT_B
                                                    : PS_SCRIPT_D;
            /* $25686 through $25692 compute $1EF5A + (region - $1E) * 4,
             * which is what SIS_SNDCUE_BIAS2 encodes; src/region.c
             * reaches the same six-entries-along base the same way. */
            sis_sound_request((int32_t)sis_sndcue[(uint8_t)(
                (int8_t)d->region + SIS_SNDCUE_BIAS2)]);
            sis_script_run(d);
            sis_sound_request(0x3C);
            rec->script_5A = 0;
            rec->mode = 4;
            rec->losses = (uint16_t)(rec->losses + 1);
            rec->countdown = 0x65;
        }
        break;

    case 0x0B:
        sis_screen_track(rec, 1);
        if (sis_rom_13ade(rec) != 0) {
            rec->countdown = 0x65;
            sis_rspawn(rec, 4);
        }
        break;

    default:
        /* $25492's signed bound: anything outside 0..$B returns. */
        break;
    }
}
