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
#include "actor.h"   /* sis_player_ahead, $15E24's tie-break */
#include "score.h"
#include "textdesc.h"

/* THE TWO CAPS, which are all the choosing $26196 does: $261A0 and
 * $261A8 are two literal longs and nothing reads a table. Mode 0 is the
 * slower limit. */
#define SIS_SPEED_CAP_MODE0 0x40000u
#define SIS_SPEED_CAP_OTHER 0x50000u

/* THE ACCUMULATOR'S WRAP POINT. $26266 compares against $A0 and $2626E
 * takes that much off, so the odometer is modulo $A0 and each wrap is
 * worth ten points. */
#define SIS_SPEED_SCORE_AT 0xA0

/* $15C46, tagged for tools/audit.py (FUN_00015c46).
 *
 * WHICH OF THE CURRENT NODE'S FOUR EXITS LIES CLOSEST to the record
 * this marble steers toward. sis_mode_dispatch asks on mode $22 and
 * hands the answer straight to sis_path_step, which rewrites the
 * cursor as path_start plus six times the chosen exit.
 *
 * THE SCORE IS NOT A DISTANCE, and pinning that is the point. Each
 * axis distance is made positive and shifted up four; the LARGER of
 * the two is then taken at full weight and the smaller at six
 * sixteenths, which is an octagonal approximation to a radius and
 * not a Euclidean one. $15CDA reaches the six by shifting right
 * three and multiplying by three, so the smaller axis is masked to
 * twelve bits on the way through.
 *
 * ITS RUNNING BEST STARTS AT $800 AND THE TEST IS STRICTLY LESS, so
 * two things follow that a port gets wrong by writing the obvious
 * loop: a scan where nothing scores below $800 answers exit 0 by
 * FALLING THROUGH rather than by winning, and a tie never displaces
 * an earlier exit.
 *
 * THE EXIT BYTE IS SIGN-EXTENDED AND THEN MULTIPLIED UNSIGNED.
 * $15C92's `mulu.w #6` takes the low word of a byte that $15C8E has
 * already widened, so a negative exit reaches far past the array
 * rather than before it. That is the ROM's arithmetic and the port
 * keeps it. */
int32_t sis_waypick(const struct sis_marble_rec *rec)
{
    /* THE TARGET IS A PLAYER SLOT. It was read through
     * struct sis_mob_head for the three fields below; the slot's own
     * type carries them at the same offsets, which SIS_MOB_HEAD_AGREES
     * in src/mobrec.h asserts. */
    const struct sis_player_rec *const t = sis_extab_t1[rec->target];
    const struct sis_spawn_node *const cur = rec->path;
    const int16_t tx = (int16_t)((int32_t)t->pos_x.all >> 19);
    const int16_t ty = (int16_t)((int32_t)t->pos_y.all >> 19);
    uint16_t best = 0x800u;
    int32_t pick = 0;
    int16_t i;

    for (i = 0; i != 4; i++) {
        /* THE BYTE POINTER KEEPS THE ROM'S ARITHMETIC. The graph is
         * carried and path_start is a real pointer, so the index would
         * naturally be `path_start + exit[i]`; that is NOT what $15C92
         * computes. It widens the byte to a word and multiplies by six,
         * so a -1 exit reaches $FFFF nodes forward rather than one
         * back, and the terminating node's four exits are all -1. */
        const struct sis_spawn_node *const n =
            (const struct sis_spawn_node *)
            ((const uint8_t *)rec->path_start
             + (uint32_t)(uint16_t)(int16_t)cur->exit[i]
               * sizeof(struct sis_spawn_node));
        const int16_t dx = (int16_t)(tx - n->cell_x);
        const int16_t dy = (int16_t)(ty - n->cell_y);
        const uint16_t ax = (uint16_t)((uint16_t)(dx < 0 ? -dx : dx) << 4);
        const uint16_t ay = (uint16_t)((uint16_t)(dy < 0 ? -dy : dy) << 4);
        const uint16_t score = (ax > ay)
            ? (uint16_t)(ax + (uint16_t)((uint16_t)(ay >> 3) * 3u))
            : (uint16_t)(ay + (uint16_t)((uint16_t)(ax >> 3) * 3u));

        if (score < best) {
            best = score;
            pick = i;
        }
    }

    return pick;
}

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
                             SIS_OFF(sis_chasetextdir[step->sound]),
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
            sis_effort_pick();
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

/* $180BE, tagged for tools/audit.py (FUN_000180be).
 *
 * WHICH SLOT IS WORKING HARDER, published for the driver above to
 * read. It sums the ABSOLUTE values of each slot's ball_dy and
 * ball_dx and copies the larger slot's pair into sis_effortpair.
 *
 * LARGER, NOT SMALLER, and the branch reads the opposite way round at
 * a glance: $18130 goes to slot 1 when slot 0's total is LESS.
 *
 * THE COMPARE IS STRICT, SO A TIE KEEPS SLOT 0. `blt` and `ble` differ
 * only there and look alike everywhere else.
 *
 * THE BYTES ARE SIGNED and it is their magnitudes that are summed, so
 * a slot of -100 and +100 ties with one of +100 and -100. The ROM's
 * abs is `tst.w`, `bge`, `neg.l` over a word moved into a cleared
 * long, which leaves an odd intermediate and the right low word; the
 * ternaries below are the same answer without the intermediate.
 *
 * sis_roll_accel CALLS IT ONLY WHEN THERE IS ONE SLOT, and the other
 * arm copies the record's own pair instead. The two agree in that
 * case: slot 1 is not in play, its bytes sum to zero, and a tie keeps
 * slot 0. */
void sis_effort_pick(void)
{
    const int8_t dy0 = sis_slots[0].ball_dy;
    const int8_t dx0 = sis_slots[0].ball_dx;
    const int8_t dy1 = sis_slots[1].ball_dy;
    const int8_t dx1 = sis_slots[1].ball_dx;
    const int16_t e0 = (int16_t)((dy0 < 0 ? -dy0 : dy0)
                                 + (dx0 < 0 ? -dx0 : dx0));
    const int16_t e1 = (int16_t)((dy1 < 0 ? -dy1 : dy1)
                                 + (dx1 < 0 ? -dx1 : dx1));
    const struct sis_player_rec *const p =
        (e0 < e1) ? &sis_slots[1] : &sis_slots[0];

    sis_effortpair[2] = (uint8_t)p->ball_dy;
    sis_effortpair[0] = (uint8_t)p->ball_dx;
}

/* $15DB6, tagged for tools/audit.py (FUN_00015db6).
 *
 * HAS THE MARBLE REACHED ITS PATH STOP, AND WHO HANDLES WHAT FOLLOWS.
 * path points at the stop, whose first two bytes are its tile
 * coordinates, SIGNED: $15DC0 and $15DD2 read them with `ext.w`/`ext.l`
 * before comparing, so a stop of $FF is tile -1 and not tile 255.
 *
 * THE POSITION NARROWS THE SAME WAY $253BC NARROWS IT, `asr.l` by $13,
 * so the low 19 bits of each axis are invisible here. Both axes must
 * agree: $15DD0 and $15DE4 each leave for the miss arm.
 *
 * THE MODE IS READ TWICE AND THE REWRITE SITS BETWEEN THE TWO READS,
 * which is the whole of the dispatch. $15DE6 turns a mode of $23 into
 * $20 on a match, and $15DFA then tests the mode AGAIN: a matching $23
 * has already become $20, so it goes to the chase with a flag of 1 and
 * CANNOT reach $15D10. Mode $23 with no match is the only route there.
 * A port that read the mode once, or read it before the rewrite, would
 * send that case to the wrong callee. */
void sis_path_arrive(struct sis_marble_rec *rec)
{
    const struct sis_spawn_node *const stop = rec->path;
    int32_t matched = 0;

    if ((int32_t)stop->cell_x == ((int32_t)rec->pos_x.all >> 19)
        && (int32_t)stop->cell_y == ((int32_t)rec->pos_y.all >> 19)) {
        if (rec->mode == 0x23u) {
            rec->mode = 0x20u;
        }
        matched = 1;
    }

    if (rec->mode == 0x23u) {
        sis_nearest(rec);
    } else {
        sis_chase_mode(rec, matched);
    }
}

/* $182BA, tagged for tools/audit.py (FUN_000182ba).
 *
 * STEER A MARBLE TOWARDS ITS TARGET, or let it fall. $15DB6 runs first
 * whatever happens and $26196 caps the result whatever happens; between
 * them the routine takes one of two arms on support_state.
 *
 * THE FALL ARM IS A TERMINAL SPEED. support_state 2 steps vel_z down
 * $6000 a call and pins it at -$50000, and writes nothing else: no
 * steering, no speed, no horizontal velocity. $1841A then re-tests the
 * byte it has just compared against 2 and branches past the step if it
 * is zero, which it cannot be; that branch is not written here,
 * because nothing can reach it and a line no input can distinguish is
 * worse than its absence. The fact is recorded rather than coded.
 *
 * THE TARGET IS A RECORD, NAMED BY ITS INDEX ACROSS THE EXTENT TABLES.
 * $182E8 loads a long from sis_extab_t1 plus four times `target`, which
 * runs off the end of that eight-byte table and into the ones beside
 * it: index 0 and 1 are the player slots, 2 and 3 the marbles, then the
 * actors and the drives. Reading past a cell is what the ROM does here
 * and the cells are adjacent so that it can.
 *
 * AND THE TARGET'S POSITION IS USED ONLY IF IT IS STILL THERE. Four
 * conditions have to hold: this marble's mode is $21, the target is
 * live, the two share a region, and the target's own mode is 0, 1 or 5.
 * Any one failing falls back to the path pointer at +$6E, whose first
 * two bytes are tile coordinates: each is shifted left nineteen, which
 * is the tile size in 16.16, and offset half a tile to its center.
 *
 * THE DISTANCE IS AN OCTAGON. $18386 takes the larger of the two
 * magnitudes plus three eighths of the smaller, each already shifted
 * right twelve, which approximates a circle closely enough to steer by
 * and costs two shifts and a multiply. Both halves are word arithmetic
 * and the comparison between them is UNSIGNED.
 *
 * THE DIVIDE IS A `divs.w` AND THE OVERFLOW MATTERS. The divisor is
 * the octagonal distance, itself the larger magnitude shifted right
 * twelve, so for any position the game can hold the quotient is
 * bounded by 4096 and fits the word. It stops fitting once a delta
 * passes $10000000: the magnitude's shift overflows the word it is
 * kept in, the distance comes back small and signed, and the 68010
 * leaves the dividend's own low half in the register instead of a
 * quotient. diff_182ba stages exactly that, which is why this uses
 * divs_w and not a C divide: the two differ only there, and only a
 * vector out of the game's range tells them apart.
 *
 * MODE $24 REPLACES THE STEP RATHER THAN SCALING IT. $183EA computes
 * $1F less the drag, floors it at zero, and rebuilds both components
 * from the step's own high bits: a marble with a drag of $1F or more
 * stops moving.
 *
 * ONE LINE HERE IS UNCHECKED AND CANNOT BE CHECKED. Breaking the
 * magnitude comparison from `>` to `>=` changes nothing, the two
 * octagon arms being the same expression when the magnitudes are
 * equal, so the ROM's `bls` and a `blo` are indistinguishable. It is
 * written the way the instruction reads and claimed as checked by
 * nothing. diff_182ba's head comment says so from the other side,
 * which is where a teeth run found it. */
void sis_roll_steer(struct sis_marble_rec *rec)
{
    sis_path_arrive(rec);

    if (rec->support_state == 2u) {
        int32_t z = (int32_t)rec->vel_z.all - 0x6000;

        if (z < -0x50000)
            z = -0x50000;
        rec->vel_z.all = (uint32_t)z;
    } else {
        /* A PLAYER SLOT AGAIN, read for `mode` alone: it is +$1A in
         * both records, which each one records beside the field. */
        const struct sis_player_rec *const tab = sis_extab_t1[rec->target];
        const uint8_t tmode = tab->mode;
        int32_t dx;
        int32_t dy;
        uint16_t mx;
        uint16_t my;
        uint16_t dist;
        int16_t ux;
        int16_t uy;
        int16_t speed;
        int32_t stepx;
        int32_t stepy;

        if (rec->mode == 0x21u && tab->status == 1u
            && rec->region == tab->region
            && (tmode == 0u || tmode == 1u || tmode == 5u)) {
            dx = (int32_t)tab->pos_x.all - (int32_t)rec->pos_x.all;
            dy = (int32_t)tab->pos_y.all - (int32_t)rec->pos_y.all;
        } else {
            const struct sis_spawn_node *const node = rec->path;

            /* $1833C: nineteen is one tile in 16.16, and $40000 is
             * half of one. */
            dx = ((int32_t)node->cell_x << 19)
                 - (int32_t)rec->pos_x.all + 0x40000;
            dy = ((int32_t)node->cell_y << 19)
                 - (int32_t)rec->pos_y.all + 0x40000;
        }

        mx = (uint16_t)((dx < 0 ? -dx : dx) >> 12);
        my = (uint16_t)((dy < 0 ? -dy : dy) >> 12);
        /* $18384's `bls` is unsigned, and the equal case takes the
         * second arm. */
        if (mx > my)
            dist = (uint16_t)(mx + 3u * (uint16_t)(my >> 3));
        else
            dist = (uint16_t)(my + 3u * (uint16_t)(mx >> 3));

        if (dist == 0u) {
            ux = 0;
            uy = 0;
        } else {
            ux = divs_w(dx, (int16_t)dist);
            uy = divs_w(dy, (int16_t)dist);
        }

        /* $183B6, unsigned again: only a distance under $40. */
        if (dist < 0x40u)
            rec->speed.all = 0x10000;

        speed = (int16_t)((int32_t)rec->speed.all >> 8);
        stepx = (muls_w(speed, ux) >> 4) - (int32_t)rec->vel_x.all;
        stepx >>= 5;
        stepy = (muls_w(speed, uy) >> 4) - (int32_t)rec->vel_y.all;
        stepy >>= 5;

        if (rec->mode == 0x24u) {
            int16_t left = (int16_t)(0x1F - (int16_t)(int8_t)rec->drag);

            if (left < 0)
                left = 0;
            stepx = muls_w((int16_t)(stepx >> 8), left) << 3;
            stepy = muls_w((int16_t)(stepy >> 8), left) << 3;
        }

        rec->vel_x.all += (uint32_t)stepx;
        rec->vel_y.all += (uint32_t)stepy;
    }

    sis_speed_step((struct sis_player_rec *)(void *)rec);
}

/* $15E24, tagged for tools/audit.py (FUN_00015e24).
 *
 * CHOOSE A MARBLE'S MODE AND WHOM IT IS AFTER. $15DB6's tail calls this
 * with the marble and a flag; the mode and the speed it writes are what
 * $182BA then steers by, so the two routines are halves of one decision
 * and the fields they share are named in mobrec.h for both.
 *
 * THE WALK KEEPS THE LAST MATCH, NOT THE NEAREST. It runs the live slot
 * count looking for a player that is live, in this marble's own region,
 * not settled, and in mode 0, 1 or 5; every match overwrites the
 * previous one and decrements a running count. Nothing compares
 * distances inside the loop.
 *
 * AND THE RUNNING COUNT IS THE SLOT COUNT'S OWN LOW BYTE. $15E42 reads
 * $400397, which is the second byte of the word at $400396 rather than a
 * cell of its own, so "the count changed" is exactly "at least one slot
 * matched" for any count the game sets. A port that kept them apart
 * could model a disagreement the board cannot have.
 *
 * TWO PLAYERS BOTH MATCHING IS A SPECIAL CASE, and a blunt one: $15EB0
 * ignores whichever slot the walk settled on and asks $15FE6 about the
 * first two, then measures the gap to the one that is BEHIND. With one
 * player, or one match of two, the walk's own answer stands.
 *
 * THE GAP IS THE SAME OCTAGON AS $182BA'S IN LONG ARITHMETIC. $15F02
 * shifts and multiplies longs where $18388 does the same sum in words,
 * so this one cannot wrap at $FFFF; the inputs are two zero-extended
 * words either way, which is why no vector can tell the widths apart.
 *
 * THE MODE LADDER. Under $280 and eligible gives $21, the chase; else a
 * set +$6C gives $22; else any mode but $23 becomes $20. Eligible means
 * a set +$6C or a region of 7 or 9, AND a clear support state: an
 * airborne marble does not take up the chase.
 *
 * A CHANGED MODE EITHER STUNS OR FORCES. Leaving $21 calls $160D4,
 * which is the stun entry and does not come back here; arriving at any
 * other mode sets the flag the caller may already have set. The flag
 * alone decides the speed write and the dispatch at the foot.
 *
 * THE ROM TESTS THAT FLAG TWICE, at $15F8E and again at $15FD2 with the
 * speed write between them. The value cannot change in between, so one
 * block is written here. The speed ladder is likewise four compares in
 * the ROM and three here: $15FAE and $15FBA both load $70, so modes $20
 * and $23 share an arm whichever way it is written. */
void sis_chase_mode(struct sis_marble_rec *rec, int32_t force)
{
    const uint8_t was = rec->mode;
    const int16_t count = (int16_t)sis_nslots;
    struct sis_player_rec *best = NULL;
    uint8_t forced = (uint8_t)force;
    int8_t left = (int8_t)(uint8_t)sis_nslots;
    /* $15E8A ADVANCES THE POINTER rather than indexing, and so does
     * this: with the slot stride at $E2 an index costs a multiply every
     * iteration. Indexing read 1.03x against the ROM and this reads
     * 0.90x, which is 192 cycles over two slots. */
    struct sis_player_rec *p = &sis_slots[0];
    int8_t i;
    uint8_t settled = 0;

    for (i = 0; (int16_t)i != count; i = (int8_t)(i + 1), p++) {
        if (p->status == 1u && rec->region == p->region
            && p->support_state != 2u
            && (p->mode == 0u || p->mode == 1u || p->mode == 5u)) {
            left = (int8_t)(left - 1);
            best = p;
        }
    }

    if ((int16_t)left != count) {
        int32_t dx;
        int32_t dy;
        uint16_t mx;
        uint16_t my;
        int32_t gap;

        if (count == 2 && left == 0) {
            best = (sis_player_ahead(&sis_slots[1], &sis_slots[0]) != 0)
                       ? &sis_slots[1]
                       : &sis_slots[0];
        }

        dx = (int32_t)best->pos_x.all - (int32_t)rec->pos_x.all;
        if (dx < 0)
            dx = -dx;
        mx = (uint16_t)(dx >> 12);
        dy = (int32_t)best->pos_y.all - (int32_t)rec->pos_y.all;
        if (dy < 0)
            dy = -dy;
        my = (uint16_t)(dy >> 12);

        /* $15EFC's `bls`: unsigned, and the equal case takes the second
         * arm, as $18384 does. */
        if (mx > my)
            gap = (int32_t)(((uint32_t)my >> 3) * 3u + (uint32_t)mx);
        else
            gap = (int32_t)(((uint32_t)mx >> 3) * 3u + (uint32_t)my);

        rec->target = (int16_t)(int8_t)best->index;

        if (gap < 0x280
            && (rec->unk_6c != 0 || rec->region == 7u || rec->region == 9u)
            && rec->support_state == 0u) {
            rec->mode = 0x21;
            settled = 1;
        } else if (rec->unk_6c != 0) {
            rec->mode = 0x22;
            settled = 1;
        }
    }

    if (settled == 0u && rec->mode != 0x23u)
        rec->mode = 0x20;

    if (was != rec->mode) {
        if (was == 0x21u)
            sis_retarget(rec);
        else
            forced = 1;
    }

    if (forced != 0u) {
        int16_t step;

        if (rec->mode == 0x21u)
            step = 0xC0;
        else if (rec->mode == 0x22u)
            step = 0x80;
        else if (rec->mode == 0x20u || rec->mode == 0x23u)
            step = 0x70;
        else
            step = 0;
        rec->speed.all = (uint32_t)((int32_t)step << 12);
        sis_mode_dispatch(rec);
    }
}

/* $160AE (FUN_000160ae): step a marble's waypoint cursor to the link
 * the given index names.
 *
 * IT SETTLES WHICH OF THE TWO POINTERS IS THE CURSOR, which mobrec.h
 * could not say from $15A78 alone: this routine READS +$6E, takes a
 * byte from inside the node it points at, and REWRITES +$6E as +$72
 * plus six times that byte. So path is the cursor and path_start is the
 * base, and the bytes at node +2 onwards are link indices rather than
 * payload. $15DB6 reads the first two of a node as a stop coordinate;
 * these are the four behind them. struct sis_spawn_node is that node,
 * and both the +2 and the 6 below are read off it rather than written
 * twice.
 *
 * THE NODE IS NOT HELD AS A POINTER TO THAT STRUCT, and the reason is
 * measured: GCC puts a struct pointer in an address register, A2 here,
 * which this routine then has to save and restore around a body of
 * eleven instructions. That cost 26 cycles, 1.15x to 1.31x, for no
 * change in what the code says. Naming the two constants through the
 * type and indexing bytes keeps both, and the object is byte-for-byte
 * what the literals produced.
 *
 * THE MULTIPLY IS UNSIGNED AND WORD WIDE AFTER TWO SIGN EXTENSIONS,
 * which is not a contradiction and is the whole character of the
 * routine. $160C2 and $160C4 widen the signed byte to a word and then
 * to a long, and $160C6 is `mulu.w #6`, which looks at the LOW WORD
 * only and treats it as unsigned. A byte of -1 therefore does not step
 * backwards by six: it becomes $FFFF and steps FORWARD by $5FFFA. The
 * cast chain below is written to say that, and diff_160ae pins it with
 * three vectors either side of the sign bit.
 *
 * 1.15x, 193 cycles against 167, AND GCC DOES NOT EMIT THE MULTIPLY AT
 * ALL. It reads the cast chain as `ext.w` then `andi.l #$FFFF`, and
 * turns the times-six into four adds: d1=d0, d1+=d0, d0+=d1, d0+=d0.
 * That is the same answer by a different route, which is the point of
 * writing the semantics rather than the instruction. It also swaps the
 * index and the cursor between A1 and D1, indexing `(2,A1,D1.l)` with
 * the index in the base register.
 *
 * The 26 cycles are the `andi.l` immediate and the shim, not the
 * arithmetic: the adds are cheaper than `mulu.w` on a 68010. */
void sis_path_step(struct sis_marble_rec *rec, int16_t idx)
{
    const int16_t link = (int16_t)rec->path->exit[idx];

    /* THE BYTE POINTER KEEPS THE ROM'S ARITHMETIC, as sis_waypick's
     * does: $160C4 widens the exit byte to a word and multiplies by
     * six, so a -1 link lands $FFFF nodes forward rather than one
     * back. */
    rec->path = (const struct sis_spawn_node *)
        ((const uint8_t *)rec->path_start
         + (uint32_t)(uint16_t)link * sizeof(struct sis_spawn_node));
}

/* The ROM takes the magnitude by zero-extending the word difference into
 * a long and negating the LONG, then reading the low word back. Only
 * that word is ever used, so a 16-bit negate is the same value at every
 * input, $8000 included, where the long route and C's own `-d` differ. */
static uint16_t path_absdiff(int16_t a, int16_t b)
{
    const int16_t d = (int16_t)(a - b);

    return (d < 0) ? (uint16_t)(0u - (uint32_t)(uint16_t)d) : (uint16_t)d;
}

/* $1605C, tagged for tools/audit.py (FUN_0001605c).
 *
 * THE MODE DISPATCH, run by sis_chase_mode above once it has written
 * the mode and the speed, and it sits between its caller and its
 * callee because that is the whole of what it does.
 *
 * TWO LIVE MODES AND EVERYTHING ELSE RETURNS. $20 steps the path at
 * index zero. $22 asks $15C46 for a waypoint index first and steps at
 * that. $21, anything below $20 and anything above $22 leave the
 * record alone.
 *
 * IT IS EQUALITY AND NOT A RANGE, which the gaps are what prove: $21
 * sits BETWEEN the two live values, so a port that read this as "$20
 * through $22" would act on it. $1F below and $23 above are the other
 * two edges. diff_1605c stages all three.
 *
 * THE ROM READS THE MODE SIGNED - `move.b`, `ext.w`, `ext.l` - and it
 * cannot matter here: the only values that do anything are $20 and
 * $22, and every other byte returns whichever way it is read. The
 * equality tests below are faithful, not a simplification. */
void sis_mode_dispatch(struct sis_marble_rec *rec)
{
    if (rec->mode == 0x20u) {
        sis_path_step(rec, 0);
    } else if (rec->mode == 0x22u) {
        sis_path_step(rec, (int16_t)sis_waypick(rec));
    }
}

/* $15D10, tagged for tools/audit.py (FUN_00015d10).
 *
 * THE NEAREST PATH NODE, parked in the record's cursor. The walk starts
 * at path_start, steps one node at a time scoring each against the
 * record's own tile position, and stores the winner's ADDRESS at +$6E -
 * which is where sis_path_arrive and sis_path_step above both read it.
 *
 * THE CURSOR IS AN INTEGER, as it is in sis_path_step: the answer is an
 * address in the machine's own space, and the host maps that space
 * somewhere else, so building it out of a host pointer would store the
 * host's. The reads still go through sis_spawn_node, so the stride is
 * that type's size and not a literal 6.
 *
 * EITHER BYTE AT -1 ENDS THE WALK, not both. $15D36 and $15D3E test them
 * separately and the loop continues only while both differ, so a node
 * whose x is a terminator stops the search even when its y is a real
 * coordinate and a later node would have won on score.
 *
 * THE SCORE IS THE OCTAGONAL ONE, the larger axis weighted by $10 plus
 * the smaller weighted by 6, compared unsigned. The seed is $400 rather
 * than the $800 $15C46 uses, so a node has to be nearer than 64 tiles on
 * its larger axis to be taken at all. */
void sis_nearest(struct sis_marble_rec *rec)
{
    const int16_t x = (int16_t)((int32_t)rec->pos_x.all >> 19);
    const int16_t y = (int16_t)((int32_t)rec->pos_y.all >> 19);
    const struct sis_spawn_node *p = rec->path_start;
    const struct sis_spawn_node *at = NULL;
    uint16_t best = 0x400u;

    for (;;) {
        const struct sis_spawn_node *const n = p;
        uint16_t dx;
        uint16_t dy;
        uint16_t d;

        if (n->cell_x == -1 || n->cell_y == -1) {
            break;
        }
        dx = (uint16_t)(path_absdiff(x, n->cell_x) * 0x10u);
        dy = (uint16_t)(path_absdiff(y, n->cell_y) * 0x10u);
        /* $15D80's `bls` takes the LARGER as the weighted term and sends
         * the smaller through the >>3 and times-three that make it six
         * sixteenths of itself. */
        d = (dy < dx) ? (uint16_t)(dx + (uint16_t)((dy >> 3) * 3u))
                      : (uint16_t)(dy + (uint16_t)((dx >> 3) * 3u));
        if (d < best) {
            best = d;
            at = p;
        }
        p++;
    }

    /* NO NODE NEARER THAN $400 LEAVES THE CURSOR NULL, which is what
     * $15D44's zeroed D1 does: the ROM stores a 0 there and every
     * reader of +$6E tests it before following. */
    rec->path = at;
}

/* $160D4, tagged for tools/audit.py (FUN_000160d4).
 *
 * RE-TARGET A STUNNED MARBLE: three statements, which is the whole
 * routine. The mode becomes $23, the search above picks a fresh node,
 * and the steering speed is stamped at 7.0 in 16.16.
 *
 * THE ORDER IS THE ROM'S AND NOTHING CAN SEE IT. The three writes land
 * in three different fields, and sis_nearest reads none of them, so no
 * final state distinguishes this order from any other. It is written
 * this way because $160DA, $160E2 and $160E8 are in this order, not
 * because a check could tell.
 *
 * EVERY CALLER IS OURS, so the patched entry is never executed: $1BC88
 * reaches it twice from bump.c, $158F6 twice from marble.c, and
 * sis_chase_mode once from this file. Both of its instruments plant the
 * call rather than wait for it, which is why a dead shim costs nothing
 * here and is still worth emitting - the entry patch is what makes a
 * planted Atari $160D4 reach OUR sis_nearest. */
void sis_retarget(struct sis_marble_rec *rec)
{
    rec->mode = 0x23u;
    sis_nearest(rec);
    rec->speed.all = 0x70000u;
}
