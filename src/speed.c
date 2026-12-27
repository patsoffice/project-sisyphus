/* The speed limit on a rolling record: $261BC, which clamps a velocity
 * pair and keeps the player's distance odometer.
 *
 * THE ROLL CHAIN BELONGS HERE WHEN IT LANDS. $17F66, $1815A and $182BA
 * are the three routines that reach this one, through the $26196 wrapper
 * that picks the cap, and they are the marble's own physics rather than
 * any record family's: that is what this file is for, and why it is not
 * in marble.c, which holds the type $02 records.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "speed.h"
#include "bios.h"

#include "cpuops.h"  /* absl_l and divu_w, both of them the ROM's own */
#include "memmap.h"
#include "membus.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h" /* sis_drag, the curve $25E7C reads too */
#include "score.h"

/* THE TWO CAPS, which are all the choosing $26196 does: $261A0 and
 * $261A8 are two literal longs and nothing reads a table. Mode 0 is the
 * slower limit. */
#define SIS_SPEED_CAP_MODE0 0x40000u
#define SIS_SPEED_CAP_OTHER 0x50000u

/* THE ACCUMULATOR'S WRAP POINT. $26266 compares against $A0 and $2626E
 * takes that much off, so the odometer is modulo $A0 and each wrap is
 * worth ten points. */
#define SIS_SPEED_SCORE_AT 0xA0

/* $261BC, tagged for tools/audit.py (FUN_000261bc).
 *
 * CLAMP A ROLLING RECORD'S SPEED, and on the way, if it is a player's,
 * count the distance toward the score.
 *
 * THE MAGNITUDE IS $25E7C'S, INSTRUCTION FOR INSTRUCTION: the larger
 * axis plus three eighths of the smaller, each taken as a magnitude with
 * `neg.l` semantics. $261DE is `bcs` where $25E9E is `bls`, so the two
 * disagree only on equal axes, where both arms answer the same.
 *
 * THE ODOMETER IS FOR THE TWO PLAYER SLOTS AND NOTHING ELSE. $26208 and
 * $26212 compare the record pointer against $400018 and $4000FA
 * outright, which is the same idiom $1BC88 uses, and the field it writes
 * is at +$C4: an actor record is $60 bytes and does not have one, so the
 * test is what keeps this routine safe to call with any of them.
 *
 * WHAT GOES IN IS THE CURVE, NOT THE SPEED. The band and the fraction
 * index sis_drag exactly as $25E7C's drag does, and the interpolated
 * entry is then shifted down NINE before being added. The same curve
 * therefore does two jobs: how much speed to shed, and how much ground
 * was covered.
 *
 * THE WRAP TEST IS SIGNED AND IS STRICTLY GREATER. $26266 is `cmpi.w`
 * with `ble` skipping, so an accumulator of exactly $A0 does not pay
 * out; it pays on the next frame.
 *
 * THE CLAMP IS SKIPPED WHEN THE CAP IS NOT EXCEEDED, and $26286 is
 * `bcc`, an UNSIGNED compare of cap against magnitude. Both are built
 * from magnitudes so neither can be negative, which is why no vector can
 * tell this from a signed one.
 *
 * AND THE DIVISOR CAN BE ZERO. `(mag >> 8)` is zero for any magnitude
 * under $100, and this routine has no floor where $25E7C has one at
 * $25F08: a cap below such a magnitude would take a divide-by-zero trap
 * on the board. No guard is written, for the reason actor.c's note
 * gives: a guard would answer where the board traps. The caps the game
 * passes are $40000 and $50000, so the branch needs a magnitude above
 * those to be taken at all. */
void sis_speed_limit(struct sis_player_rec *rec, uint32_t cap)
{
    uint32_t ax = absl_l(rec->vel_x.all);
    uint32_t ay = absl_l(rec->vel_y.all);
    uint32_t mag;

    if (ay < ax)
        mag = ax + (uint32_t)((uint16_t)(ay >> 3) * 3u);
    else
        mag = ay + (uint32_t)((uint16_t)(ax >> 3) * 3u);

    if (rec == &sis_slots[0] || rec == &sis_slots[1]) {
        uint16_t band = (uint16_t)((mag >> 15) & 0x0Fu);
        uint16_t frac = (uint16_t)((mag >> 12) & 7u);
        int16_t here = (int16_t)sis_drag[band];
        int16_t there = (int16_t)sis_drag[band + 1u];
        int32_t step = (int32_t)here
                       + (((int32_t)(int16_t)(there - here)
                           * (int32_t)(int16_t)frac) >> 3);

        rec->score_acc = (uint16_t)(rec->score_acc + (uint16_t)(step >> 9));
        if ((int16_t)rec->score_acc > SIS_SPEED_SCORE_AT) {
            rec->score_acc = (uint16_t)(rec->score_acc - SIS_SPEED_SCORE_AT);
            sis_score_add(rec, 10);
        }
    }

    if (cap < mag) {
        uint16_t factor = divu_w(cap << 6, (uint16_t)(mag >> 8));

        rec->vel_x.all = (uint32_t)
            (muls_w((int16_t)((int32_t)rec->vel_x.all >> 8),
                    (int16_t)factor) >> 6);
        rec->vel_y.all = (uint32_t)
            (muls_w((int16_t)((int32_t)rec->vel_y.all >> 8),
                    (int16_t)factor) >> 6);
    }
}

/* $26196, tagged for tools/audit.py (FUN_00026196).
 *
 * PICK THE CAP AND APPLY IT. Eleven instructions: read the record's
 * mode, choose between two literal limits, and hand both to $261BC.
 *
 * THE TEST IS `tst.b` ON THE MODE, so mode 0 alone takes the lower cap
 * and every other mode takes the higher: not "mode 1", and no table.
 *
 * ALL THREE OF ITS CALL SITES ARE THE ROLL CHAIN. $180B0 in $17F66,
 * $182AC in $1815A and $1843C in $182BA, which is why this file is
 * where the three of them belong when they land.
 *
 * NO FRAME OF ITS OWN. $26196 saves no registers, so its record pointer
 * is at $4(SP) where $261BC's is at $18(SP); the shim below takes it
 * from the first slot. */
void sis_speed_step(struct sis_player_rec *rec)
{
    sis_speed_limit(rec, rec->mode == 0u ? SIS_SPEED_CAP_MODE0
                                         : SIS_SPEED_CAP_OTHER);
}
/* The sound request this routine makes, kept so a host vector can see
 * that it asked once and with what. */
struct sis_2b50_call sis_chase_sound;

/* $1815A, tagged for tools/audit.py (FUN_0001815a).
 *
 * A LOOP AND NOT A CHAIN OF CALLS. $1821E branches back to $18162,
 * which re-reads sis_chasecur, so reaching a waypoint consumes it and
 * asks the same question of the next one. A script whose every
 * remaining waypoint is within reach is walked to its end in one call,
 * and each one that is reached asks for its own sound.
 *
 * THE DISTANCE TEST IS UNSIGNED AND IT IS `>=`. $181D0 and $181D6 are
 * `cmp.w` against $20 followed by `bls`, which branches when $20 is
 * lower or SAME, so a marble exactly $20 away on either axis is still
 * steering rather than arriving.
 *
 * THE WAYPOINT IS A TILE AND THE MARBLE IS NOT. $18178's `asl.l #$13`
 * puts the tile in the same units as the position, and $1817E's
 * $40000 is half a tile: the target is the tile's MIDDLE.
 *
 * divs_w AND NOT `/`, FOR THE LIBCALL AND NOT THE OVERFLOW. $18242 and
 * $18248 divide a 32-bit distance by a 16-bit magnitude, and on the
 * 68010 a quotient too large for sixteen bits leaves the DESTINATION
 * alone. That cannot happen here: the magnitude is at least the larger
 * axis, and each distance is under that axis plus one shifted back up
 * by twelve, so no quotient reaches $1000 by much and none reaches
 * $8000. A teeth run swapped in a plain `/` and every group passed.
 *
 * It stays divs_w anyway, for the reason that does bite: `/` on a
 * 32-bit dividend compiles to __divsi3, which `make audit` fails on and
 * which costs about 200 cycles a call. */
void sis_roll_chase(struct sis_player_rec *rec)
{
    for (;;) {
        const struct sis_chase_step *step = sis_chasecur;
        int32_t dx;
        int32_t dy;
        int32_t speed_long;
        uint16_t adx;
        uint16_t ady;

        if (step->tile_x == 0) {
            return;
        }

        dx = (int32_t)((uint32_t)(int32_t)step->tile_x << 19)
             - (int32_t)rec->pos_x.all + 0x40000;
        dy = (int32_t)((uint32_t)(int32_t)step->tile_y << 19)
             - (int32_t)rec->pos_y.all + 0x40000;
        speed_long = (int32_t)((uint32_t)(int32_t)step->speed << 16);

        adx = (uint16_t)(absl_l((uint32_t)dx) >> 12);
        ady = (uint16_t)(absl_l((uint32_t)dy) >> 12);

        if (adx >= 0x20u || ady >= 0x20u) {
            int16_t speed;
            int16_t nx;
            int16_t ny;
            uint16_t mag;

            /* THE MAGNITUDE IS UNSIGNED THROUGHOUT. $18228 is `lsr.w`
             * and $1822A `mulu.w`, and $18222's compare is `bls`: the
             * larger axis plus three eighths of the smaller, which is
             * the same cheap hypotenuse sis_speed_limit takes. */
            if (adx <= ady) {
                mag = (uint16_t)(ady + (uint16_t)((uint16_t)(adx >> 3) * 3u));
            } else {
                mag = (uint16_t)(adx + (uint16_t)((uint16_t)(ady >> 3) * 3u));
            }

            /* THE ZERO ARM CANNOT BE REACHED, and it is kept because
             * $1823C is the ROM's. Both axes are absolute and the gate
             * above needs one of them at $20 or more, and the magnitude
             * is the larger of the two plus something, so it is at
             * least $20 whenever this is reached at all. A teeth run
             * replaced the arm's answer and every group passed; the
             * mutation was dropped as unreachable rather than left
             * looking uncaught. */
            if (mag == 0u) {
                nx = 0;
                ny = 0;
            } else {
                nx = divs_w(dx, (int16_t)mag);
                ny = divs_w(dy, (int16_t)mag);
            }

            /* CLOSE IN, THE SCRIPT'S OWN SPEED IS DROPPED. $18258
             * replaces the whole long with $C000, which the shift below
             * then reads as $C0. */
            if (mag < 0x40u) {
                speed_long = 0xC000;
            }
            speed = (int16_t)(speed_long >> 8);

            rec->vel_x.all = (uint32_t)
                ((int32_t)rec->vel_x.all
                 + (((muls_w(speed, nx) >> 4) - (int32_t)rec->vel_x.all) >> 3));
            rec->vel_y.all = (uint32_t)
                ((int32_t)rec->vel_y.all
                 + (((muls_w(speed, ny) >> 4) - (int32_t)rec->vel_y.all) >> 3));

            if (rec->support_state != 0) {
                int32_t pull = (int32_t)rec->unk_08.all - 0x6000;

                if (pull < -0x50000) {
                    pull = -0x50000;
                }
                rec->unk_08.all = (uint32_t)pull;
            }

            sis_speed_step(rec);
            return;
        }

        /* THE WAYPOINT IS REACHED. Its sound is asked for first, unless
         * the byte is negative, and only then does the cursor move. */
        if (step->sound >= 0) {
            bios_stage_sound(&sis_chase_sound,
                             at_u32(SIS_CHASESOUND_ADDR
                                    + (uint32_t)((uint16_t)
                                        (int16_t)((int16_t)step->sound << 2))),
                             0x3400u, 0x5Au);
        }

        step++;
        if (step->tile_x == 0) {
            sis_chasetimer = 1;
            rec->timer.sixths = -1;  /* $FF: countdown.h's stop value */
        }
        sis_chasecur = (struct sis_chase_step *)step;
    }
}

/* THE TEN CLASSES THE TRACKBALL STEERS. $17FA8 through $17FF2 test them
 * one at a time, in this order, and a miss falls through to the pull
 * arm. Nine are a run with a hole in it: $2D through $31 and $38
 * through $3B, with $32 through $37 left out, and zero on its own. */
static int roll_steered(uint8_t cls)
{
    switch (cls) {
    case 0x00:
    case 0x2D:
    case 0x2E:
    case 0x2F:
    case 0x30:
    case 0x31:
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x3B:
        return 1;
    default:
        return 0;
    }
}

/* $17F66, tagged for tools/audit.py (FUN_00017f66).
 *
 * FOUR PATHS, AND ONLY THE FIRST SKIPS THE SPEED STEP. $17F6E and
 * $17F78 return outright on a status of 2 or 3, and $17F96 branches past
 * $180B0 as well, so the attract chaser is the one arm that does not
 * end in sis_speed_step. The other two fall into it.
 *
 * THE ATTRACT WORD OUTRANKS THE REST. When sis_master is 1 the chaser
 * drives the marble and nothing below runs, which is the arm this takes
 * for the whole of attract.
 *
 * THE EFFORT PAIR IS A ROUND TRIP THROUGH WORK RAM. $18008 and $18010
 * write the record's two trackball bytes to $4006AA and $4006A8, and
 * $18018 and $18022 read them straight back; when sis_nslots is 1,
 * $180BE fills the same two cells instead and the record's own bytes go
 * unread. Writing straight into locals would agree on every input and
 * still be wrong: $28468 reads this pair afterwards.
 *
 * X COMES FROM +$C7 AND Y IS NEGATED. $18010 puts ball_dx at $4006A8,
 * which $18032 scales into the x velocity, and $18008 puts ball_dy at
 * $4006AA, which $1802C negates first. */
void sis_roll_accel(struct sis_player_rec *rec)
{
    if (rec->status == 2 || rec->status == 3) {
        return;
    }

    if (sis_master == 1) {
        sis_roll_chase(rec);
        return;
    }

    if (rec->support_state != 2 && roll_steered(rec->cls)) {
        int32_t dx;
        int32_t dy;

        if (sis_nslots == 1) {
            sis_rom_180be();
        } else {
            sis_effortpair[2] = (uint8_t)rec->ball_dy;
            sis_effortpair[0] = (uint8_t)rec->ball_dx;
        }

        dx = (int32_t)(int16_t)(int8_t)sis_effortpair[0] * 0x160;
        dy = -((int32_t)(int16_t)(int8_t)sis_effortpair[2] * 0x160);

        /* MODES 1 AND 5 SCALE THE PUSH BY WHAT IS LEFT OF THE DRAG, and
         * mode 5 alone will not go below four. $1805C takes the drag
         * from $1F as a WORD, so a drag above $1F gives a negative
         * scale and pushes the marble backwards; mode 5's floor is what
         * stops that, and mode 1 has no floor at all. */
        if (rec->mode == 1 || rec->mode == 5) {
            int16_t scale = (int16_t)(0x1F - (int16_t)(int8_t)rec->drag);

            if (rec->mode == 5 && scale < 4) {
                scale = 4;
            }
            /* muls_w AND NOT A PLAIN `*`. $18072's multiply is 16 by
             * 16, and written as one GCC widened both sides first and
             * called __mulsi3 twice, parking the scale in an address
             * register on the way, which is the symptom cpuops.h
             * describes. */
            dx = muls_w((int16_t)(dx >> 8), scale) * 8;
            dy = muls_w((int16_t)(dy >> 8), scale) * 8;
        }

        rec->vel_x.all += (uint32_t)dx;
        rec->vel_y.all += (uint32_t)dy;
    } else if (rec->support_state != 0) {
        /* THE PULL, and $1808E's `tst.b` is what keeps it off a marble
         * with no support state at all. $18094 takes $6000 off +$08
         * every frame and $1809C holds it at -$50000. */
        int32_t pull = (int32_t)rec->unk_08.all - 0x6000;

        /* `<` and `<=` are the same test here, since the arm assigns
         * the bound it compared against. $1809C's `bge` is the ROM's
         * and is kept; a teeth run confirmed the other spelling is
         * indistinguishable. */
        if (pull < -0x50000) {
            pull = -0x50000;
        }
        rec->unk_08.all = (uint32_t)pull;
    }

    sis_speed_step(rec);
}
