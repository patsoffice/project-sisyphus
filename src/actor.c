/* The type $04 actors: $14966, the chase, and $1493C, the walk over
 * all four of them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "actor.h"

#include "cpuops.h"
#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "sight.h"

/* $14966, tagged for tools/audit.py (FUN_00014966).
 *
 * ONE ACTOR, ONE FRAME. Three blocks, each with its own gate, and a
 * dead record at +$18 leaves before any of them.
 *
 * THE FIRST BLOCK PACES AN ANIMATION the way $25FC2 paces a player's:
 * +$24 counts the frames a step has had and +$25 is how many it gets.
 * Under the limit only a mode of 2 steps the machine; at or over it the
 * counter clears and the sequence pointer advances by the SIGNED step
 * at +$26 scaled by four. Landing on a terminator, or back on the home
 * pointer, rewinds and always steps the machine; a positive step that
 * rewound also folds the velocity into the position, but only for a
 * mode of 0 or 3.
 *
 * THE SECOND BLOCK IS THE CHASE, for modes 1, 5 and 6, gated on the
 * phase counter at +$27 being inside 6 to $25. It writes the record's
 * ground from a hop table and the live arc, finds a target through
 * sis_extab_t1, and either steers toward it or stops dead.
 *
 * THE MATCH WANTS FIVE THINGS of the target, and failing ANY of them
 * CLEARS the velocity rather than leaving it: live, the same region as
 * the actor, a clear +$36, a ground equal to the arc just measured, and
 * a mode of 0, 1, 5 or 7. The difference between a failed match and a
 * skipped chase is exactly this clear, which is why the gate above
 * leaves the velocity alone.
 *
 * THE SCORE IS OCTAGONAL AND DONE IN WORD OPS: max plus three eighths
 * of the min, on deltas shifted right twelve. $15670 does the same
 * shape in long ops and $15148 in signed ones, so there is no shared
 * helper and this comment is why.
 *
 * THE MAGNITUDES ARE TRUNCATED TO WORDS AND COMPARED UNSIGNED. $14B00
 * keeps the low word of |dx| >> 12, so a delta of $10000000 reads as a
 * magnitude of zero, and $14B14 is `bls`. Both matter: the truncation
 * is what makes the divide below reachable at all.
 *
 * THE DIVIDE CAN OVERFLOW, and the 68010 then leaves its DESTINATION
 * alone, so the caller reads the low word of the dividend where a
 * truncating divide hands back the quotient's. cpuops.h's divs_w is
 * that instruction and was written for this line; J14 of
 * diff_14966.rhai asked the board what happens and got $F80000.
 *
 * A ZERO SCORE DOES NOT ZERO THE VELOCITY. $14B3E clears the quotients
 * and falls into the blend, so each long becomes seed plus ((0 - seed)
 * >> 5). A port that returned early there passes the failed-match
 * vector and plays wrong.
 *
 * THREE BREAKS HERE CANNOT FAIL AND WERE WRITTEN TO CHECK THAT. The
 * two redundant-looking casts, `(int8_t)` on +$26 and on the hop byte,
 * are no-ops: the field is already int8_t and the hop byte is already
 * uint8_t, so widening either "unsigned" changes nothing and the casts
 * document the ROM's ext rather than carrying the signedness. What
 * carries it is the DECLARATION. The third is the chase window: read
 * unsigned it is shut for every value outside 6 to $25 just as it is
 * read signed, because $26 through $FF all fail the upper test.
 *
 * THE MOVE IS PROVISIONAL. The two position longs are saved to
 * sis_save_x and sis_save_y, the velocity is added, the point is
 * republished, and the arc is asked for again: if it changed, both
 * longs go back. So an actor cannot walk off its own height. */
void sis_actor_tick(struct sis_actor_rec *rec)
{
    /* $1496E. */
    if (rec->status == 0) {
        return;
    }

    /* $14976. */
    rec->tick = (uint8_t)(rec->tick + 1);
    if ((int8_t)rec->rate > (int8_t)rec->tick) {
        if (rec->mode == 2) {
            sis_rom_15148(rec);
        }
    } else {
        rec->tick = 0;
        rec->anim += (uint32_t)((int32_t)(int8_t)rec->step * 4);

        if (rd_be32(SIS_AT(rec->anim)) == 0xFFFFFFFFu
            || rec->anim_home == rec->anim) {
            rec->anim = rec->anim_home;
            if ((int8_t)rec->step > 0
                && (rec->mode == 0 || rec->mode == 3)) {
                rec->pos_x.all += rec->vel_x.all;
                rec->pos_y.all += rec->vel_y.all;
            }
            sis_rom_15148(rec);
        } else if (rec->mode == 2) {
            sis_rom_15148(rec);
        }
    }

    /* $14A0A. */
    if (rec->mode == 1 || rec->mode == 5 || rec->mode == 6) {
        if ((int8_t)rec->phase > 5 && (int8_t)rec->phase < 0x26) {
            const struct sis_player_rec *me =
                (const struct sis_player_rec *)(const void *)rec;
            const struct sis_player_rec *t;
            uint32_t arc;
            int8_t hop;

            sis_publish_point(me);
            arc = sis_ground(1);

            hop = (int8_t)*SIS_AT(SIS_ACTHOP_ADDR
                                  + (uint32_t)(int16_t)(int8_t)
                                    (rec->phase - 6));
            rec->ground.all = (uint32_t)(((int32_t)hop << 16)
                                         + (int32_t)arc);

            t = SIS_AS_CONST(struct sis_player_rec,
                             rd_be32(SIS_AT(SIS_EXTAB_T1_ADDR
                                            + (uint32_t)((int32_t)
                                                         rec->target * 4))));

            if (t->status == 1
                && rec->region == t->region
                && t->support_state == 0
                && arc == t->ground.all
                && (t->mode == 0 || t->mode == 1 || t->mode == 5
                    || t->mode == 7)) {
                int32_t dx = (int32_t)t->pos_x.all - (int32_t)rec->pos_x.all;
                int32_t dy = (int32_t)t->pos_y.all - (int32_t)rec->pos_y.all;
                uint16_t mx;
                uint16_t my;
                uint16_t score;
                int16_t qx;
                int16_t qy;
                int32_t tx;
                int32_t ty;

                rec->vel_x.all = (uint32_t)(dx >> 4);
                rec->vel_y.all = (uint32_t)(dy >> 4);

                mx = (uint16_t)((dx < 0 ? -dx : dx) >> 12);
                my = (uint16_t)((dy < 0 ? -dy : dy) >> 12);

                if (mx > my) {
                    score = (uint16_t)(mx + 3u * (uint16_t)(my >> 3));
                } else {
                    score = (uint16_t)(my + 3u * (uint16_t)(mx >> 3));
                }

                if (score == 0) {
                    qx = 0;
                    qy = 0;
                } else {
                    qx = divs_w(dx, (int16_t)score);
                    qy = divs_w(dy, (int16_t)score);
                }

                tx = muls_w(0x800, qx) >> 4;
                ty = muls_w(0x800, qy) >> 4;

                rec->vel_x.all += (uint32_t)
                    ((tx - (int32_t)rec->vel_x.all) >> 5);
                rec->vel_y.all += (uint32_t)
                    ((ty - (int32_t)rec->vel_y.all) >> 5);
            } else {
                rec->vel_x.all = 0;
                rec->vel_y.all = 0;
            }

            sis_save_x = rec->pos_x.all;
            sis_save_y = rec->pos_y.all;
            rec->pos_x.all += rec->vel_x.all;
            rec->pos_y.all += rec->vel_y.all;
            sis_publish_point(me);
            if (arc != sis_ground(1)) {
                rec->pos_x.all = sis_save_x;
                rec->pos_y.all = sis_save_y;
            }
        }

        rec->phase = (uint8_t)(rec->phase + 1);
    }

    sis_actor_sight(rec);
}

/* $1493C, tagged for tools/audit.py (FUN_0001493c).
 *
 * THE DRIVER ABOVE THE TICK, and all of it: four records from $401302
 * on a $60 stride, each handed to $14966 in turn. No gate, no early
 * exit, no answer. The status test every record needs is the tick's
 * own first act, so this walks dead records too and that is the ROM's
 * arrangement rather than an oversight here.
 *
 * The count and the stride are the ROM's literals, `cmpi.b #4` against
 * a byte counter and `moveq #$60`, and they are the map's row for
 * sis_actorrec as well, so the walk is the typed array.
 */
void sis_actor_tick_all(void)
{
    uint8_t i;

    for (i = 0; i < SIS_ACTORREC_COUNT; i++) {
        sis_actor_tick(&sis_actorrec[i]);
    }
}
