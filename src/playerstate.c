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

#include <stddef.h>  /* ptrdiff_t, for the offset index */

#include "playerstate.h"

#include "acid.h"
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
#include "scriptdata.h"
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
 * writes from $138D4 and $138E6 for the same two flavors. Both files
 * name the same two entry points out of scriptdata.h; each used to
 * spell the pair as cartridge addresses, which was one fact written
 * down twice and the reason given for not sharing it. */
#define PS_FLAVOR_B 0x0Bu
#define PS_FLAVOR_D 0x0Du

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

/* THE FOUR-QUADRANT FOLD $13BA6 OPENS WITH. sis_sine is a quarter
 * circle of 102 entries, round($4000 * cos(i / 64)), and the ring
 * walks a full 402 steps - 2 * pi * 64 - so three quarters of the
 * circle have to come out of the one quarter stored.
 *
 * THE BOUNDS ARE 100, 201, 301 AND 401 and the arms are not
 * symmetric: the second quadrant reflects about 200 for the cosine
 * and about 100 for the sine, the third about 201 and 301, the
 * fourth about 401 and 301. Writing one reflection and reusing it
 * gives the right answer in two quadrants and the wrong sign in the
 * other two.
 *
 * It answers through pointers because the ROM answers in two
 * registers, D2 and D4, and a caller that needed only one would
 * still pay for both. */
static void ring_fold(int16_t a, int16_t *c, int16_t *s)
{
    if (a <= 100) {
        *c = (int16_t)sis_sine[a];
        *s = (int16_t)sis_sine[100 - a];
    } else if (a < 201) {
        *c = (int16_t)-sis_sine[200 - a];
        *s = (int16_t)sis_sine[a - 100];
    } else if (a <= 301) {
        *c = (int16_t)-sis_sine[a - 201];
        *s = (int16_t)-sis_sine[301 - a];
    } else {
        *c = (int16_t)sis_sine[401 - a];
        *s = (int16_t)-sis_sine[a - 301];
    }
}

/* $13ADE, tagged for tools/audit.py (FUN_00013ade).
 *
 * THE MARBLE RE-FORMING AFTER A FALL: eight particles laid out
 * around a ring that shrinks as the effect runs, drawn by whichever
 * display walk reads the two arrays it writes.
 *
 * THE COUNTER AT +$57 IS EITHER A REQUEST OR A COUNT. $64, $65 and
 * $66 are requests and reseed it to $30, $18 or $24, zeroing the
 * angle; anything else is already a count. The byte is then
 * decremented WHATEVER IT HELD, so a reseeded $30 leaves $2F on the
 * very first call, and the routine answers 1 only when that
 * decrement reaches zero.
 *
 * MODE $0B RUNS THE RADIUS BACKWARDS. $13B3C makes the working
 * count $24 minus itself, so the ring grows where every other mode
 * shrinks it.
 *
 * SPREAD DOES DOUBLE DUTY, as the ROM's register did: half of it is
 * the radius, and the whole of it lifts the ring up the screen.
 *
 * THE CENTER IS ONE LONG AND THE ANGLE IS SOMEWHERE ELSE, which is
 * the mistake this port made first and the differential caught on
 * its first vector. $13B6A reads +$1E as a long and $13B72 shifts it
 * right sixteen, so the center's column is that long's HIGH word and
 * its row the low - trail[0] here, which is sis_screenpos and
 * already says which half is which. The ANGLE is +$2E, a different
 * field: $13B02 clears it on a reseed and $13B4A reads it back. Both
 * are tenants' names, trail and fall_tile_x, and using one for both
 * leaves the angle stuck at zero while every particle still lands
 * somewhere plausible.
 *
 * THE ANGLE ADVANCES TWICE AND BY DIFFERENT AMOUNTS. $13B4E adds
 * $A once per call, which is the ring turning; $13D04 adds $32 per
 * particle, which is 402 / 8 and is the spacing between them. A
 * port that used one constant for both would still draw a ring, and
 * it would stop turning.
 *
 * THE TWO OUTPUT ARRAYS ARE CROSSED. Accepted particles 0 to 3 go
 * to ori[] at +$A4 and 4 upwards to sight[] at +$38, which is the
 * reverse of the order the arrays appear in. The index counts
 * ACCEPTED particles; the sprite tag counts LOOP TURNS, $10B plus
 * the turn, so a particle rejected by the bounds leaves a gap in
 * the tags and none in the arrays.
 *
 * THE FIELD NAMES BELONG TO THE OTHER TENANTS. +$A4 is $1C014's
 * orientation descriptors and +$38 is sis_height's answers; both
 * are three-word triples and this effect writes a tag then an x
 * then a y into each. Reading `code`, `first`, `off_x` here is
 * ugly and it is the truth: a cast to a particle-shaped struct
 * would read better and alias two live types. */
int32_t sis_ring_step(struct sis_player_rec *rec)
{
    int16_t ticks = (int16_t)(int8_t)rec->countdown;
    const int16_t cx = rec->trail[0].w.col;
    const int16_t cy = rec->trail[0].w.row;
    const int8_t *const offs = sis_partoffs;
    int16_t spread;
    int16_t radius;
    int16_t angle;
    int16_t placed = 0;
    int16_t i;

    if (ticks == 0x64) {
        rec->countdown = 0x30u;
        rec->fall_tile_x = 0;
    } else if (ticks == 0x65) {
        rec->countdown = 0x18u;
        rec->fall_tile_x = 0;
    } else if (ticks == 0x66) {
        rec->countdown = 0x24u;
        rec->fall_tile_x = 0;
    }

    ticks = (int16_t)(int8_t)rec->countdown;
    rec->countdown = (uint8_t)(rec->countdown - 1u);

    if (rec->mode == 0x0Bu) {
        spread = (int16_t)(0x24 - ticks);
    } else {
        spread = ticks;
    }

    radius = (int16_t)(spread >> 1);

    angle = (int16_t)(rec->fall_tile_x + 0xA);
    if (angle >= 0x192) {
        angle = (int16_t)(angle - 0x192);
    }
    rec->fall_tile_x = angle;

    for (i = 0; i < 4; i++) {
        rec->sight[i].first = 0;
        rec->ori[i].code = 0;
    }

    for (i = 0; i < 8; i++) {
        int16_t cos_a;
        int16_t sin_a;
        int16_t rcos;
        int16_t rsin;
        int16_t x;
        int16_t y;

        ring_fold(angle, &cos_a, &sin_a);
        rcos = (int16_t)(((int32_t)radius * cos_a) >> 12);
        rsin = (int16_t)(((int32_t)radius * sin_a) >> 12);

        x = (int16_t)(offs[(ptrdiff_t)i * 2]
                      + (int16_t)(rsin + cx - rcos));
        y = (int16_t)(offs[(ptrdiff_t)i * 2 + 1]
                      + (int16_t)(spread + cy
                                  - (int16_t)(((int32_t)rsin
                                               + (int32_t)rcos) >> 1)));

        if (x > -8 && x < 0x120 && y > -8 && y < 0xF0) {
            const uint16_t tag = (uint16_t)(0x10B + i);

            if (placed < 4) {
                rec->ori[placed].code = (int16_t)tag;
                rec->ori[placed].x = x;
                rec->ori[placed].y = y;
            } else {
                rec->sight[placed - 4].first = tag;
                rec->sight[placed - 4].off_x = x;
                rec->sight[placed - 4].off_y = y;
            }

            placed++;
        }

        angle = (int16_t)(angle + 0x32);
        if (angle >= 0x192) {
            angle = (int16_t)(angle - 0x192);
        }
    }

    rec->shadow = 1u;

    return rec->countdown == 0u ? 1 : 0;
}

/* $13D38, tagged for tools/audit.py (FUN_00013d38).
 *
 * THE MARBLE BEING EATEN, which is a different event from $13ADE's
 * re-forming above: eight particles strung along a path from the
 * record's own position to the drive record that swallowed it.
 *
 * IT SHARES THREE THINGS WITH THE RING and differs in the fourth. The
 * offset table, the crossed output arrays and the answer are the same;
 * where the ring puts its particles around a circle, this walks them
 * down a two-legged path.
 *
 * THE TARGET COMES THROUGH TWO INDIRECTIONS. +$58 indexes the pointer
 * table at $1F016, which is sis_drivetab, and the drive record it names
 * supplies the destination in its +$4E screen position. That record's
 * flavor byte then picks one of two offset pairs, which is the only
 * branch in the setup. $25658 sign-extends the class byte, so the
 * caller's own lookup and this one read the same entry for a class of
 * $FF: the one BEFORE the table.
 *
 * THE PHASE RUNS BACKWARDS AND THE PATH HAS THREE ZONES. The working
 * value is $20 minus the count, less twice the particle number, so a
 * particle ahead of the phase sits at the source, one past 8 is skipped
 * outright, and the four in between interpolate - zone 0 to 3 along the
 * first leg, 4 to 7 along the second.
 *
 * A SKIPPED PARTICLE STILL CONSUMES ITS TWO OFFSET BYTES, which is what
 * a port drops: $13EC2's `addq.l #2,A3` is the skip arm's whole body.
 * Indexing the table by the LOOP counter rather than by a cursor is
 * what keeps that right here, since the cursor is the thing that would
 * fall behind.
 *
 * THE SHIFTS FLOOR AND C WOULD TRUNCATE. $13E46 is `asr.l #2` on a
 * signed product, so a negative delta rounds DOWN; writing the same
 * thing as `/ 4` rounds toward zero and the differential's own model
 * carries an fdiv helper for exactly this reason.
 *
 * THE FIELD NAMES BELONG TO THE OTHER TENANTS, as they do in the ring:
 * +$A4 is $1C014's orientation descriptors and +$38 is sis_height's
 * answers, both three-word triples that this effect fills with a tag,
 * an x and a y. */
int32_t sis_trail_step(struct sis_player_rec *rec)
{
    const int16_t ticks = (int16_t)(int8_t)rec->countdown;
    const int16_t phase = (int16_t)(0x20 - ticks);
    const struct sis_drive_rec *const d = SIS_AS_CONST(
        struct sis_drive_rec,
        at_u32(SIS_DRIVETAB_ADDR
               + (uint32_t)((int32_t)(int8_t)rec->cls * 4)));
    const int8_t *const offs = sis_partoffs;
    const int16_t sx = rec->trail[0].w.col;
    const int16_t sy = rec->trail[0].w.row;
    int16_t ax = d->screen.w.col;
    int16_t ay = d->screen.w.row;
    int16_t bx;
    int16_t by;
    int16_t legx;
    int16_t legy;
    int16_t endx;
    int16_t endy;
    int16_t placed = 0;
    int16_t i;

    rec->countdown = (uint8_t)(rec->countdown - 1u);

    if (d->flavor == PS_FLAVOR_D) {
        ax = (int16_t)(ax - 5);
        ay = (int16_t)(ay + 5);
        bx = (int16_t)(ax - 0x1C);
        by = (int16_t)(ay - 0x0E);
    } else {
        ax = (int16_t)(ax + 3);
        ay = (int16_t)(ay + 5);
        bx = (int16_t)(ax + 0x1C);
        by = (int16_t)(ay - 0x0E);
    }

    legx = (int16_t)(bx - sx);
    legy = (int16_t)(by - sy);
    endx = (int16_t)(ax - bx);
    endy = (int16_t)(ay - by);

    for (i = 0; i < 4; i++) {
        rec->sight[i].first = 0;
        rec->ori[i].code = 0;
    }

    for (i = 0; i < 8; i++) {
        const int16_t at = (int16_t)(phase - (int16_t)(i * 2));
        int16_t px;
        int16_t py;

        if (at >= 8) {
            continue;
        }

        if (at < 0) {
            px = sx;
            py = sy;
        } else if (at < 4) {
            px = (int16_t)((int16_t)(((int32_t)at * legx) >> 2) + sx);
            py = (int16_t)((int16_t)(((int32_t)at * legy) >> 2) + sy);
        } else {
            const int16_t e = (int16_t)(at - 4);

            px = (int16_t)((int16_t)(((int32_t)e * endx) >> 2) + bx);
            py = (int16_t)((int16_t)(((int32_t)e * endy) >> 2) + by);
        }

        {
            const uint16_t tag = (uint16_t)(0x10B + i);
            const int16_t x = (int16_t)(offs[(ptrdiff_t)i * 2] + px);
            const int16_t y = (int16_t)(offs[(ptrdiff_t)i * 2 + 1] + py);

            if (placed < 4) {
                rec->ori[placed].code = (int16_t)tag;
                rec->ori[placed].x = x;
                rec->ori[placed].y = y;
            } else {
                rec->sight[placed - 4].first = tag;
                rec->sight[placed - 4].off_x = x;
                rec->sight[placed - 4].off_y = y;
            }

            placed++;
        }
    }

    rec->shadow = 1u;

    return rec->countdown == 0u ? 1 : 0;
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
        done = (int16_t)sis_ring_step(rec);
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
        sis_acid_pull(rec);
        sis_anim_step(rec);
        sis_screen_track(rec, 1);
        sis_gate(rec);
        break;

    case 0x0A:
        /* THE FULL LONG HERE, unlike case 4: $2564E is `tst.l D0`. */
        sis_screen_track(rec, 1);
        if (sis_trail_step(rec) != 0) {
            struct sis_drive_rec *const d = SIS_AS(
                struct sis_drive_rec,
                at_u32(SIS_DRIVETAB_ADDR + (uint32_t)(
                           (int32_t)(int8_t)rec->cls * 4)));
            int32_t ix;

            d->script_pc = d->flavor == PS_FLAVOR_B
                               ? SIS_OFF(sis_script_kill0b)
                               : SIS_OFF(sis_script_kill0d);
            /* $25686 through $25692 compute $1EF5A + (region - $1E) * 4,
             * which is sis_regioncue; src/region.c reaches the same
             * table the same way. */
            ix = (int32_t)(int8_t)d->region - SIS_CUE_ORIGIN;
            if (ix >= 0 && ix < (int32_t)SIS_REGIONCUE_COUNT) {
                sis_sound_request((int32_t)sis_regioncue[ix]);
            }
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
        if (sis_ring_step(rec) != 0) {
            rec->countdown = 0x65;
            sis_rspawn(rec, 4);
        }
        break;

    default:
        /* $25492's signed bound: anything outside 0..$B returns. */
        break;
    }
}
