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

#include "cpuops.h"  /* absl_l and divu_w, both of them the ROM's own */
#include "players.h"
#include "recmap.h"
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
