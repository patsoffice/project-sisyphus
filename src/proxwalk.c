/* proxwalk.c - $29CCE: one marble against all 25 drive records.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * 5364 bytes and the largest arm count in the cartridge: a 55-entry jump
 * table on the drive record's `flavor` byte, reaching forty distinct
 * bodies. Most of them are a window test and two stores, which is why
 * the byte count is so far ahead of what the routine does.
 *
 * FOUR DELTAS, COMPUTED ONCE PER RECORD AND USED BY EVERY ARM. The pixel
 * pair is the record's whole position against the published point
 * (sis_pub_x, sis_pub_y) and the tile pair is that position shifted
 * right three against the published tile (sis_tile_x, sis_tile_y). An
 * arm uses one pair or the other and never both for the same axis: the
 * pixel pair is for things with an extent and the tile pair for things
 * that occupy whole cells. $29D70 and $29D7A are `asr.w`, so the tile
 * shift is arithmetic and a record left of the origin lands on a
 * negative tile rather than a huge one.
 *
 * THE ENTRY SNAPSHOT IS NOT AN OPTIMIZATION. $29CEC through $29D2A copy
 * six published words and the velocity pair into the frame BEFORE any
 * arm runs, and the arms that call sis_query_point rewrite four of those
 * cells. So the windows every later record is tested against are the
 * ones that held when the walk began, and a port reading the globals
 * where they stand would test record 7 against record 3's answer. The
 * two velocity longs are snapshotted for the same reason: $29FD0 and its
 * five siblings read the velocity the marble had on ENTRY to decide
 * which way it was traveling, after an earlier arm may have rewritten
 * it.
 *
 * TWO READS AT $29D0C AND $29D12 ARE DEAD, loading sis_prev_tile_x and
 * then sis_prev_tile_y into the same register, which is overwritten
 * before either is used. $121B8 has four of the same kind; they are
 * Atari's compiler, not Atari's program, and they are not reproduced.
 *
 * $40068C IS READ AS A WORD HERE and declared a long in the map, which
 * is not a contradiction: $29D2A is `move.w (0x0040068c).l`, so what
 * two arms compare against $3FC4 is the HIGH half of the saved ground,
 * its whole part. Nothing in this routine reads the fraction.
 *
 * THE OCTAGONAL METRIC IS proximity.h's, used four times here against
 * $17CB8's one and $2637A's one. Each use is 16-bit: $29F76 and its
 * three siblings add with `add.w`, and the two that go on to divide load
 * the sum into an address register with `movea.w` and then read only the
 * low word back. A uint16_t cast on the shared helper's answer is that
 * truncation, and it matters because the sum can exceed $FFFF for the
 * wide windows case $1E and case $1F admit.
 */

#include <stdint.h>

#include "proxwalk.h"

#include "cpuops.h"       /* asl_l and divs_w, for the three steer folds */
#include "heightfield.h"  /* sis_plane_hit, sis_query_point, sis_ground */
#include "marble.h"       /* sis_marble_despawn, the non-player arm of $12 */
#include "membus.h"       /* SIS_AT and SIS_AS_CONST, for the two tables */
#include "memmap.h"       /* the bounce flags and the four ROM pointers */
#include "mobrec.h"       /* struct sis_drive_rec, struct sis_frame */
#include "players.h"      /* struct sis_player_rec */
#include "proximity.h"    /* sis_prox and the shared octagonal metric */
#include "recmap.h"       /* sis_driverec, sis_slots and the published words */
#include "rng.h"          /* sis_rand, which case $0A and case $22 consult */
#include "heightfield.h"  /* sis_restore_point, $2648C */
#include "script.h"       /* sis_script_run */
#include "scriptdata.h"   /* sis_script_goal, the launch entry */
#include "setup.h"        /* sis_impact and sis_rspawn */
#include "sndcue.h"       /* sis_15884 and sis_sound_request */

/* $2B072. WHICH VALUES OF `cls` LET THE WALK GO ON, and the set is not
 * the set the tail sounds on: $3B and $2D through $3A are here and not
 * there. Zero is in it, which is what lets a record that matched nothing
 * fall through to the next one.
 *
 * NAME THE EDIT THAT MAKES THIS FAIL: drop $3B and the walk stops at the
 * first record of that flavor, so every record after it goes untested.
 * diff_29cce's break vector is what reads the other direction, planting
 * a 5 that is NOT in this set and checking that record 1 never marks. */
static int cls_continues(uint8_t cls)
{
    switch (cls) {
    case 0x00u:
    case 0x10u:
    case 0x17u:
    case 0x18u:
    case 0x2Du:
    case 0x2Eu:
    case 0x2Fu:
    case 0x30u:
    case 0x31u:
    case 0x32u:
    case 0x33u:
    case 0x34u:
    case 0x35u:
    case 0x36u:
    case 0x37u:
    case 0x38u:
    case 0x39u:
    case 0x3Au:
    case 0x3Bu:
        return 1;
    default:
        return 0;
    }
}

/* $2B108 and $2B154, which test the same nine values against the final
 * and the entry `cls`. A SUBSET of the set above by nine of nineteen:
 * these are the flavors whose arms mark and nothing more, and the cue
 * pair is the sound of the marble arriving on one and leaving it. */
static int cls_sounds(uint8_t cls)
{
    switch (cls) {
    case 0x10u:
    case 0x17u:
    case 0x18u:
    case 0x32u:
    case 0x33u:
    case 0x34u:
    case 0x35u:
    case 0x36u:
    case 0x37u:
        return 1;
    default:
        return 0;
    }
}

/* $29F50 and its three siblings: the octagonal distance of a signed
 * pixel pair, truncated the way the ROM truncates it. The absolute value
 * is taken on a long and used as a word, which proximity.h's note
 * already covers for its own two callers. */
static uint16_t octdist(int16_t dx, int16_t dy)
{
    uint16_t adx = (uint16_t)(dx < 0 ? -dx : dx);
    uint16_t ady = (uint16_t)(dy < 0 ? -dy : dy);

    return (uint16_t)sis_prox_metric(adx, ady);
}

/* $2ABEA and $2AD86, the steering fold, which the ROM writes out twice
 * with the two axes swapped and keeps here as one function because the
 * two copies differ in NOTHING but their already-offset arguments.
 *
 * THE DIVIDEND IS BUILT ZERO-EXTENDED AND THEN SHIFTED, which is why
 * asl_l is spelled rather than a multiply: $2AC48 loads the delta's low
 * word into a cleared long and shifts left sixteen, so a negative delta
 * arrives as its two's complement word in the HIGH half and the low half
 * is zero. divs_w then carries the 68010's overflow rule, which is the
 * half a C divide gets wrong.
 *
 * A ZERO METRIC IS ITS OWN ARM and clears both quotients rather than
 * dividing, which is $2AC66. The caller scales by four and ADDS. */
static void steer_add(struct sis_player_rec *rec, int16_t dx, int16_t dy)
{
    uint16_t len = octdist(dx, dy);
    int16_t qx;
    int16_t qy;

    if (len == 0u) {
        qx = 0;
        qy = 0;
    } else {
        qx = divs_w((int32_t)asl_l((uint32_t)(uint16_t)dx, 16u), (int16_t)len);
        qy = divs_w((int32_t)asl_l((uint32_t)(uint16_t)dy, 16u), (int16_t)len);
    }

    rec->vel_x.all += (uint32_t)((int32_t)qx << 2);
    rec->vel_y.all += (uint32_t)((int32_t)qy << 2);
}

/* $29CCE, tagged for tools/audit.py (FUN_00029cce). */
void sis_proxwalk(struct sis_player_rec *rec)
{
    const int16_t s_tile_x = (int16_t)sis_tile_x;
    const int16_t s_tile_y = (int16_t)sis_tile_y;
    const int16_t s_pub_x = sis_pub_x;
    const int16_t s_pub_y = sis_pub_y;
    const int32_t s_vel_x = (int32_t)rec->vel_x.all;
    const int32_t s_vel_y = (int32_t)rec->vel_y.all;
    const int16_t s_norm = sis_norm;
    const int16_t s_gnd = (int16_t)(sis_save_gnd >> 16);
    const uint8_t entry_cls = rec->cls;
    uint8_t i;

    rec->cls = 0;

    for (i = 0; i != (uint8_t)SIS_DRIVEREC_COUNT; i++) {
        struct sis_drive_rec *d = &sis_driverec[i];
        int16_t rx;
        int16_t ry;
        int16_t dx;
        int16_t dy;
        int16_t tdx;
        int16_t tdy;

        /* $29D48 JUMPS PAST THE BREAK TEST, not to it: a dead record
         * cannot end the walk however `cls` stands. */
        if (d->status == 0u) {
            continue;
        }

        rx = d->pos_x.w.whole;
        ry = d->pos_y.w.whole;
        dx = (int16_t)(rx - s_pub_x);
        dy = (int16_t)(ry - s_pub_y);
        tdx = (int16_t)((int16_t)(rx >> 3) - s_tile_x);
        tdy = (int16_t)((int16_t)(ry >> 3) - s_tile_y);

        /* $29D8A and $29D96 bound the table at 5 and $3B; a flavor
         * outside that runs no arm and DOES reach the break test, which
         * is what `default` falling out of the switch gives. */
        switch (d->flavor) {

        /* $29F40. The pure metric hit: inside $38 of the record and both
         * axes reflect. The only arm that reaches the distance without
         * a window test first. */
        case 0x05u:
            if (octdist(dx, dy) < 0x38u) {
                sis_bounce_y[0] = 1u;
                sis_bounce_x[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        /* $29E22, THE GOAL, and the one arm that reads the other player.
         * Within eight pixels on both axes, with the vertical velocity
         * long at rest, it either ends the race or launches the marble.
         *
         * THE ANIMATION PAIR DECIDES WHICH. A record whose shown frame
         * list is still its own ($3E against $46) and whose delay has
         * run out is the finished goal; anything else restores the saved
         * position and leaves, which is the arm that keeps a marble from
         * driving through a goal that has not opened. */
        case 0x0Au:
            if (dx > -8 && dx < 8 && dy > -8 && dy < 8
                && rec->unk_08.all == 0u) {
                if (d->anim == d->anim_a && d->delay == 0) {
                    const struct sis_player_rec *other;
                    uint32_t at;

                    /* $29E78 reads the pointer out of ROM rather than
                     * indexing sis_slots: the table is the same two
                     * addresses, and reading it is what the ROM does. */
                    at = rd_be32(SIS_AT(SIS_EXTAB_T1_ADDR
                                       + (uint32_t)asl_l(
                                           (uint32_t)(1
                                                      - (int32_t)(int8_t)
                                                        rec->index), 2u)));
                    other = SIS_AS_CONST(struct sis_player_rec, at);

                    if (sis_nslots == 2u && other->status == 1u
                        && other->cls == 0x0Au) {
                        /* $29E94. Both finished: the saved point
                         * goes back and the velocities stop dead. */
                        sis_restore_point(rec);
                        rec->vel_y.all = 0u;
                        rec->vel_x.all = 0u;
                    } else {
                        /* $29EA8. THE LAUNCH: snap to the goal, drop
                         * three units of height, and throw the marble
                         * off on a random pair. */
                        rec->pos_x.all = d->pos_x.all;
                        rec->pos_y.all = d->pos_y.all;
                        rec->ground.all -= 0x30000u;
                        rec->unk_08.all = 0xA0000u;
                        rec->vel_x.all =
                            (uint32_t)((int32_t)sis_rand(0x2000) - 0x1000);
                        /* $29EEA MASKS THE ANSWER TO A WORD before
                         * subtracting, which is why this is spelled with
                         * a cast rather than a signed add: $13A98 leaves
                         * D0's high half alone and the ROM throws it
                         * away here. */
                        rec->vel_y.all = (uint32_t)(-0x25000
                                                    - (int32_t)(uint16_t)
                                                      sis_rand(0xA000));
                        rec->support_state = 2u;
                        sis_15884();
                        rec->mode = 3u;
                        rec->cls = d->flavor;
                        rec->unk_59 = 0x0Fu;
                        d->script_pc = SIS_OFF(sis_script_goal);
                        sis_script_run(d);
                    }
                } else {
                    /* $29F2C. */
                    rec->pos_x.all = sis_save_x;
                    rec->pos_y.all = sis_save_y;
                }
            }
            break;

        /* $2AB88 and $2AD20, the two halves of one wall: a run that
         * steers the marble along itself in the middle and lets it
         * through at one end. They are separate flavors because the two
         * ends face opposite ways, and the only difference below is
         * which axis carries which window.
         *
         * THE ANIMATION IDENTITY IS THE GATE. Neither arm runs unless
         * the record is showing one particular frame list, which is what
         * makes these two a specific piece of scenery rather than a
         * shape. */
        case 0x0Bu:
            if (d->mode != 0u && d->anim_a == SIS_OFF(sis_anim_22016)) {
                if (dx >= -12 && dx < 0x1C && dy >= -0x20 && dy < -8) {
                    /* $29ABBE, the near end: step into mode 10 and take
                     * the record's INDEX as the class, not its flavor. */
                    if (dx >= 0 && dx < 0x10 && dy >= -0x0F) {
                        rec->mode = 0x0Au;
                        rec->countdown = 0x20u;
                        rec->cls = d->index;
                    } else {
                        steer_add(rec, (int16_t)(dx - 8),
                                  (int16_t)(dy + 0x0C));
                    }
                } else if (dx >= -12 && dx < 0x1C && dy >= -8 && dy < 0x10
                           && s_norm < 0x3FC4) {
                    /* $2ACAA. The far end, and the saved position is
                     * what decides between a respawn and a bounce: a
                     * marble that was already inside the window last
                     * frame gets the respawn. */
                    int16_t px = (int16_t)(rx - (int16_t)(sis_save_x >> 16));
                    int16_t py = (int16_t)(ry - (int16_t)(sis_save_y >> 16));

                    if (px >= -12 && px < 0x1C && py >= -8 && py < 0x10
                        && s_gnd < 0x3FC4) {
                        rec->countdown = 0x65u;
                        sis_rspawn(rec, 4);
                    } else {
                        sis_bounce_y[0] = 1u;
                        sis_bounce_x[0] = 1u;
                    }
                }
            }
            break;

        case 0x0Du:
            if (d->mode != 0u && d->anim_a == SIS_OFF(sis_anim_220a6)) {
                if (dx >= -0x20 && dx < -8 && dy >= -12 && dy < 0x1C) {
                    if (dx >= -0x0F && dy >= 0 && dy < 0x10) {
                        rec->mode = 0x0Au;
                        rec->countdown = 0x20u;
                        rec->cls = d->index;
                    } else {
                        steer_add(rec, (int16_t)(dx + 0x0C),
                                  (int16_t)(dy - 8));
                    }
                } else if (dx >= -8 && dx < 0x10 && dy >= -12 && dy < 0x1C
                           && s_norm < 0x3FC4) {
                    int16_t px = (int16_t)(rx - (int16_t)(sis_save_x >> 16));
                    int16_t py = (int16_t)(ry - (int16_t)(sis_save_y >> 16));

                    if (px >= -12 && px < 0x1C && py >= -8 && py < 0x10
                        && s_gnd < 0x3FC4) {
                        rec->countdown = 0x65u;
                        sis_rspawn(rec, 4);
                    } else {
                        sis_bounce_y[0] = 1u;
                        sis_bounce_x[0] = 1u;
                    }
                }
            }
            break;

        /* $2A9A2, THE EATER, and the only arm whose window comes out of
         * the sprite rather than out of a constant: the four extent
         * bytes of the frame the record is currently showing, each
         * widened to a word and negated, which turns the sprite's own
         * box into a catch area around it.
         *
         * A MARBLE ALREADY INSIDE IT LAST FRAME IS PULLED IN; one that
         * has just crossed the edge bounces off instead. The pull is a
         * unit vector on the OPPOSITE of the offset pair, scaled by 64,
         * which walks the marble into the middle rather than away. */
        case 0x0Cu:
            if (d->mode != 0u) {
                const struct sis_frame *f =
                    SIS_AS_CONST(struct sis_frame,
                                 rd_be32(SIS_AT(d->anim)));
                int16_t hi_x = (int16_t)(3 - (int16_t)f->off_x);
                int16_t hi_y = (int16_t)(3 - (int16_t)f->off_y);
                int16_t lo_x = (int16_t)(-((int16_t)f->off_x
                                           + (int16_t)f->ext_x + 3));
                int16_t lo_y = (int16_t)(-((int16_t)f->off_y
                                           + (int16_t)f->ext_y + 3));
                int16_t px = (int16_t)(rx - (int16_t)(sis_save_x >> 16));
                int16_t py = (int16_t)(ry - (int16_t)(sis_save_y >> 16));

                if (dx >= lo_x && dx < hi_x && dy >= lo_y && dy < hi_y) {
                    if (px < lo_x || px >= hi_x || py < lo_y || py >= hi_y) {
                        /* $2AB7A. */
                        sis_bounce_y[0] = 1u;
                        sis_bounce_x[0] = 1u;
                    } else {
                        int16_t ix = (int16_t)(dx + 4);
                        int16_t iy = (int16_t)(dy + 4);
                        uint16_t len = octdist(ix, iy);
                        int16_t qx;
                        int16_t qy;

                        /* $2AB1E. A ZERO METRIC ANSWERS $1000 AND 0 and
                         * not a pair of zeros, which is the one place
                         * this differs from steer_add: a marble exactly
                         * on the anchor is pushed along +x rather than
                         * left where it stands. */
                        if (len == 0u) {
                            qx = 0x1000;
                            qy = 0;
                        } else {
                            qx = divs_w((int32_t)asl_l(
                                            0u - (uint32_t)(uint16_t)ix,
                                            16u), (int16_t)len);
                            qy = divs_w((int32_t)asl_l(
                                            0u - (uint32_t)(uint16_t)iy,
                                            16u), (int16_t)len);
                        }

                        rec->vel_x.all = (uint32_t)((int32_t)qx << 6);
                        rec->vel_y.all = (uint32_t)((int32_t)qy << 6);

                        /* $2AB36. The animation and the cue are set ONCE
                         * and the mode unconditionally, so a marble
                         * already in mode 1 keeps being pulled without
                         * the sound firing again. */
                        if (rec->mode != 1u) {
                            rec->anim_tick = 0u;
                            rec->anim_rate = 2u;
                            rec->script_5A = SIS_ANIM_CAUGHT_ADDR;
                            sis_sound_request(0x39);
                        }
                        rec->mode = 1u;
                        sis_impact(rec, 0);
                        rec->countdown = 0x3Cu;
                        rec->drag = 0u;
                    }
                }
            }
            break;

        /* $2A1E4, $2A210 and $2A234: the three plain marks, on a tile
         * window and nothing else. $10 takes a span, $17 wants the
         * column exact and $18 the row. */
        case 0x10u:
            if (tdx >= 0 && tdx < 0x10 && tdy >= 0 && tdy < 0x0E) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x17u:
            if (tdx == 0 && tdy <= 0 && tdy > -0x12) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x18u:
            if (tdx <= 0 && tdx > -0x12 && tdy == 0) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        /* $2A360 AND $2A5E6, THE TWO LIFTS, which differ only in the
         * three height thresholds and in the direction they throw. Each
         * is four decisions deep on sis_norm alone: mark, hand to the
         * plane walker, stop dead, or launch.
         *
         * THE MARK IS NOT EXCLUSIVE WITH THE REST. $2A39E falls through
         * into the plane test, so a marble can be marked and then killed
         * in the same pass, which is what the second and narrower window
         * is for. */
        case 0x12u:
            if (tdx > -3 && tdx < 3 && tdy > -2 && tdy < 5
                && s_norm > 0x3F40) {
                if (tdx >= 0 && tdy >= 0 && tdy < 4) {
                    rec->cls = d->flavor;
                    rec->unk_59 = 0xFFu;
                }

                if (s_norm >= 0x3F78) {
                    if (sis_plane_hit(rec, (const struct sis_mob_head *)
                                      (const void *)d, 0) != 0) {
                        return;
                    }
                } else if (tdx >= 0) {
                    if (s_norm >= 0x3F60) {
                        rec->vel_y.all = 0u;
                        rec->vel_x.all = 0u;
                    } else if (rec == &sis_slots[0] || rec == &sis_slots[1]) {
                        /* $2A3FA. A PLAYER ONLY: the slot is thrown to a
                         * fixed point, and sis_prox picks which of two
                         * columns by whether anything is already there. */
                        rec->support_state = 0u;
                        rec->unk_59 = 0x12u;
                        rec->vel_x.all = 0x40000u;
                        rec->vel_y.all = 0u;
                        rec->pos_x.all = (uint32_t)
                            ((int32_t)(int16_t)(sis_prox(rec, 0x20C, 0x264,
                                                         0x70) == 0
                                                ? 0x20C : 0x204) << 16);
                        rec->pos_y.all = 0x2640000u;
                        sis_query_point(rec);
                        rec->ground.all = sis_ground(0);
                        rec->mode = 3u;
                        sis_15884();
                        sis_sound_request(0x35);
                    } else {
                        /* $2A47A. Anything else is simply taken out. */
                        sis_marble_despawn((struct sis_marble_rec *)
                                           (void *)rec, 1, 1);
                    }
                }
            }
            break;

        case 0x20u:
            if (tdx > -2 && tdx < 3 && tdy > -1 && tdy < 5
                && s_norm > 0x3F80) {
                if (tdx >= 0 && tdy < 4) {
                    rec->cls = d->flavor;
                    rec->unk_59 = 0xFFu;
                }

                if (s_norm >= 0x3FB0) {
                    if (sis_plane_hit(rec, (const struct sis_mob_head *)
                                      (const void *)d, 0) != 0) {
                        return;
                    }
                } else if (tdx >= 0) {
                    if (s_norm >= 0x3FA0) {
                        rec->vel_y.all = 0u;
                        rec->vel_x.all = 0u;
                    } else {
                        /* $2A66C. NO PLAYER TEST HERE, which is the one
                         * structural difference from case $12: every
                         * record that reaches this is launched. */
                        rec->support_state = 0u;
                        rec->unk_59 = 0x12u;
                        rec->vel_x.all = 0u;
                        rec->vel_y.all = (uint32_t)-0x40000;
                        rec->pos_x.all = 0x26C0000u;
                        rec->pos_y.all = (uint32_t)
                            ((int32_t)(int16_t)(sis_prox(rec, 0x26C, 0x254,
                                                         0x70) == 0
                                                ? 0x254 : 0x25C) << 16);
                        sis_query_point(rec);
                        rec->ground.all = sis_ground(0);
                        rec->cls = d->flavor;
                        rec->mode = 3u;
                        sis_15884();
                        sis_sound_request(0x35);
                    }
                }
            }
            break;

        /* $2A492. One body for two flavors, and the ROM shares the jump
         * table entry rather than duplicating it. The tile row decides:
         * on the record's own row it launches, off it the plane walker
         * handles the hit. */
        case 0x13u:
        case 0x14u:
            if (dx >= -0x18 && dx < 0x20 && dy >= -0x10 && dy < 0x18) {
                if (tdy == 0 && tdx >= 0 && tdx < 3) {
                    rec->unk_59 = 0x12u;
                    rec->vel_x.all = 0u;
                    rec->vel_y.all = 0x40000u;
                    rec->pos_x.all = 0x29C0000u;
                    rec->pos_y.all = (uint32_t)
                        ((int32_t)(int16_t)(sis_prox(rec, 0x29C, 0x2E4,
                                                     0x70) == 0
                                            ? 0x2E4 : 0x2DC) << 16);
                    sis_query_point(rec);
                    rec->ground.all = sis_ground(0);
                    rec->cls = d->flavor;
                    rec->mode = 3u;
                    sis_15884();
                    sis_sound_request(0x35);
                } else if (sis_plane_hit(rec, (const struct sis_mob_head *)
                                         (const void *)d, 2) != 0) {
                    return;
                }
            }
            break;

        /* $2A738. The one arm whose outcome depends on the exact height
         * rather than a range: at $3F74 it lifts the hop arc by two, and
         * at or below $3F94 it keeps climbing. Past that it launches,
         * and the launch publishes the ground it computed into
         * sis_save_gnd, which no other arm does. */
        case 0x22u:
            if (tdy == 1 && tdx == 1) {
                if (s_norm <= 0x3F94) {
                    if (s_norm == 0x3F74) {
                        rec->ground.all += 0x20000u;
                    }
                    rec->unk_08.all += 0x9000u;
                    rec->vel_y.all = 0u;
                    rec->vel_x.all = 0u;
                    rec->support_state = 2u;
                } else {
                    int16_t col;

                    rec->support_state = 0u;
                    rec->unk_59 = 0x12u;
                    rec->vel_x.all = 0u;
                    rec->vel_y.all = (uint32_t)-0x40000;

                    /* $2A792. A COIN FLIP PICKS WHICH COLUMN IS TRIED
                     * FIRST and sis_prox then rejects it if something is
                     * standing there, so the pair of answers is the four
                     * combinations rather than two. */
                    if (sis_rand(2) != 0) {
                        col = sis_prox(rec, 0x2DC, 0x2B0, 0x70) == 0
                              ? 0x2DC : 0x2AC;
                    } else {
                        col = sis_prox(rec, 0x2AC, 0x2B0, 0x70) == 0
                              ? 0x2AC : 0x2DC;
                    }
                    rec->pos_x.all = (uint32_t)((int32_t)col << 16);
                    rec->pos_y.all = 0x2B00000u;
                    sis_query_point(rec);
                    rec->ground.all = sis_ground(0);
                    sis_save_gnd = rec->ground.all;
                    rec->cls = d->flavor;
                    rec->mode = 3u;
                    sis_15884();
                    sis_sound_request(0x36);
                }
            }
            break;

        /* $2A87A. The same launch shape once more, gated on a tile cell
         * and a height ceiling, with cue $46 BEFORE the move rather than
         * $35 after it. */
        case 0x25u:
            if (tdx >= 0 && tdx <= 1 && tdy >= 0 && tdy <= 1
                && s_norm < 0x3FE0) {
                int16_t row;

                rec->support_state = 0u;
                sis_sound_request(0x46);
                rec->unk_59 = 0x12u;
                rec->vel_x.all = 0x40000u;
                rec->vel_y.all = 0u;

                if (sis_rand(2) != 0) {
                    row = sis_prox(rec, 0xF0, 0x100, 0x70) == 0
                          ? 0x100 : 0x140;
                } else {
                    row = sis_prox(rec, 0xF0, 0x140, 0x70) == 0
                          ? 0x140 : 0x100;
                }
                rec->pos_x.all = 0xF00000u;
                rec->pos_y.all = (uint32_t)((int32_t)row << 16);
                sis_query_point(rec);
                rec->ground.all = sis_ground(0);
                rec->cls = d->flavor;
                rec->mode = 3u;
                sis_15884();
                sis_sound_request(0x35);
            }
            break;

        /* $2A564, $2A5AA, $2A6F2, $2A83E and $2A966: five windows that
         * do nothing but hand the record to the plane walker with a
         * different list index. The index is the arm's whole content. */
        case 0x15u:
            if (dx >= -0x18 && dx < 0x28 && dy >= -0x18 && dy < 0x28
                && s_norm < 0x3F40
                && sis_plane_hit(rec, (const struct sis_mob_head *)
                                 (const void *)d, 1) != 0) {
                return;
            }
            break;

        case 0x16u:
            if (dx >= -0x10 && dx < 0x20 && dy >= -0x10 && dy < 0x18
                && sis_plane_hit(rec, (const struct sis_mob_head *)
                                 (const void *)d, 3) != 0) {
                return;
            }
            break;

        case 0x21u:
            if (tdx >= -1 && tdx < 4 && tdy >= -1 && tdy < 3
                && s_norm < 0x3F60
                && sis_plane_hit(rec, (const struct sis_mob_head *)
                                 (const void *)d, 4) != 0) {
                return;
            }
            break;

        case 0x23u:
        case 0x24u:
            if (dx >= -0x10 && dx < 0x20 && dy >= -0x18 && dy < 0x28
                && sis_plane_hit(rec, (const struct sis_mob_head *)
                                 (const void *)d, 5) != 0) {
                return;
            }
            break;

        case 0x26u:
        case 0x27u:
            if (dx >= -0x18 && dx < 0x28 && dy >= -0x18 && dy < 0x28
                && sis_plane_hit(rec, (const struct sis_mob_head *)
                                 (const void *)d, 6) != 0) {
                return;
            }
            break;

        /* $29FA4 THROUGH $2A1E0, THE SIX EDGES.
         *
         * EACH INNER END NAMES ONE BOUND WHERE THE ROM NAMES TWO, and
         * the missing half is the one the outer window already fixed:
         * $29FC2 re-tests `dy > -8` eight instructions after $29FA4
         * established it. Sixteen of those across these six edges and
         * the two lifts, all of them Atari's compiler rather than
         * Atari's program, all dropped by GCC before the image is
         * written, and cppcheck reports every one as a condition that
         * is always true. They are gone rather than suppressed: a
         * tautology kept to look faithful is still a tautology, and the
         * windows themselves are unchanged.
         *
         * Each raises one flag
         * unconditionally and the other only when the marble is leaving
         * through the near or the far side WITH the velocity carrying it
         * that way, which is what keeps a marble traveling along an
         * edge from being reflected into it.
         *
         * THE VELOCITY IS THE ENTRY SNAPSHOT, not the field, which is
         * what the file header's second paragraph is about: an earlier
         * record's arm may already have rewritten the pair. */
        case 0x1Au:
            if (dy > -8 && dy < 0x20 && dx > -12 && dx < 0) {
                if ((dy < 0 && s_vel_y < 0) || (dy > 0x18 && s_vel_y > 0)) {
                    sis_bounce_y[0] = 1u;
                }
                sis_bounce_x[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        case 0x1Bu:
            if (dx > -8 && dx < 0x20 && dy > -12 && dy < 0) {
                if ((dx < 0 && s_vel_x < 0) || (dx > 0x18 && s_vel_x > 0)) {
                    sis_bounce_x[0] = 1u;
                }
                sis_bounce_y[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        case 0x1Cu:
            if (dx > -8 && dx < 0x20 && dy > -8 && dy < 4) {
                if ((dx < 0 && s_vel_x < 0) || (dx > 0x18 && s_vel_x > 0)) {
                    sis_bounce_x[0] = 1u;
                }
                sis_bounce_y[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        case 0x1Du:
            if (dy > -8 && dy < 0x20 && dx > -8 && dx < 4) {
                if ((dy < 0 && s_vel_y < 0) || (dy > 0x18 && s_vel_y > 0)) {
                    sis_bounce_y[0] = 1u;
                }
                sis_bounce_x[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        /* $2A182 and $2A124, the two LONG edges, eleven tiles across
         * where the four above are four. Their inner windows sit at the
         * two ends of that run rather than beside each other. */
        case 0x1Eu:
            if (dx > -12 && dx < 0x5E && dy > -0x0E && dy < 0) {
                if ((dx < -4 && s_vel_x < 0) || (dx > 0x56 && s_vel_x > 0)) {
                    sis_bounce_x[0] = 1u;
                }
                sis_bounce_y[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        case 0x1Fu:
            if (dy > -12 && dy < 0x54 && dx > -0x0E && dx < 0) {
                if ((dy < -4 && s_vel_y < 0) || (dy > 0x4C && s_vel_y > 0)) {
                    sis_bounce_y[0] = 1u;
                }
                sis_bounce_x[0] = 1u;
                sis_sound_request(0x42);
            }
            break;

        /* $2A258 THROUGH $2A35C AND $2AE90 THROUGH $2B070: nineteen
         * marks on a tile window, written out because the ROM writes
         * them out, differing in nothing but the two spans and whether
         * the ground long has to match.
         *
         * THE GROUND TEST SPLITS THEM IN TWO. $32 through $37 mark on
         * the window alone; $2D through $31 and $38 through $3B compare
         * the record's ground against the marble's as a LONG, fraction
         * included, so a marble a sixteenth of a unit off the platform
         * does not mark. */
        case 0x32u:
            if (tdx >= 0 && tdx < 4 && tdy >= 0 && tdy < 2) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x33u:
            if (tdx >= 0 && tdx < 2 && tdy >= 0 && tdy < 4) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x34u:
            if (tdx >= 0 && tdx < 8 && tdy >= 0 && tdy < 0x0B) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x35u:
            if (tdx >= 0 && tdx < 3 && tdy >= 0 && tdy < 8) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x36u:
            if (tdx >= 0 && tdx < 6 && tdy >= 0 && tdy < 3) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x37u:
            if (tdx >= 0 && tdx < 2 && tdy >= 0 && tdy < 3) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x2Du:
            if (tdx >= 0 && tdx < 0x14 && tdy >= 0 && tdy < 0x0E
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x2Eu:
            if (tdx >= 0 && tdx < 2 && tdy >= 0 && tdy < 3
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x2Fu:
            if (tdx >= 0 && tdx < 0x0A && tdy >= 0 && tdy < 0x14
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x30u:
            if (tdx >= 0 && tdx < 0x13 && tdy >= 0 && tdy < 9
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x31u:
            if (tdx >= 0 && tdx < 2 && tdy >= 0 && tdy < 6
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x38u:
            if (tdx >= 0 && tdx < 0x14 && tdy >= 0 && tdy < 0x0E
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x39u:
            if (tdx >= 0 && tdx < 0x0C && tdy >= 0 && tdy < 0x0E
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x3Au:
            if (tdx >= 0 && tdx < 4 && tdy >= 0 && tdy < 2
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        case 0x3Bu:
            if (tdx >= 0 && tdx < 2 && tdy >= 0 && tdy < 3
                && d->ground.all == rec->ground.all) {
                rec->cls = d->flavor;
                rec->unk_59 = 0xFFu;
            }
            break;

        default:
            break;
        }

        /* $2B072. */
        if (!cls_continues(rec->cls)) {
            break;
        }
    }

    /* $2B108. THE EDGE, NOT THE STATE: the cue fires on a change of
     * membership and the two directions have their own sounds. */
    if (cls_sounds(rec->cls)) {
        if (!cls_sounds(entry_cls)) {
            sis_sound_request(0x43);
        }
    } else if (cls_sounds(entry_cls)) {
        sis_sound_request(0x44);
    }

    /* $2B1F8. The flags the arms raised, consumed here: the saved
     * position back and the velocity's matching long negated. */
    if (sis_bounce_x[0] != 0u) {
        rec->pos_x.all = sis_save_x;
        rec->vel_x.all = (uint32_t)-(int32_t)rec->vel_x.all;
    }
    if (sis_bounce_y[0] != 0u) {
        rec->pos_y.all = sis_save_y;
        rec->vel_y.all = (uint32_t)-(int32_t)rec->vel_y.all;
    }
}
