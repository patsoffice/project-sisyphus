/* The type $29 records: $186AC, which arms and disarms all 36.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "enemy.h"

#include "display_mob.h"
#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"
#include "romdata.h"
#include "sndcue.h"

/* $186AC, tagged for tools/audit.py (FUN_000186ac).
 *
 * ARM OR DISARM ALL THIRTY-SIX TYPE $29 RECORDS. No arguments, no
 * answer. Level word 3 and nothing else ($186BE).
 *
 * IT IS A LATCH AND NOT A SWITCH. sis_ram_760 says whether the records
 * are armed, and the routine only does something when the board and the
 * latch DISAGREE: arm when a marble is in region 4 or 5 and the latch
 * is clear, disarm when no marble is and the latch is set. Called every
 * frame, it therefore does nothing almost every frame, and the two
 * `tst.b (A3)` at $18708 and $187CC are what make that true.
 *
 * THE SCAN ADVANCES WHETHER OR NOT THE SLOT IS LIVE. $186F0 adds $E2
 * outside the status test, which reads as obvious until you have seen
 * the shape where it does not: $12896's own slot walk advances INSIDE
 * its test and skips the rest of the array after one dead slot.
 *
 * THE RANDOM PICKS A PAIR OF TABLES, NOT A TABLE. $1871E draws one of
 * four and $18732 takes the matching long from sis_lvl3_sel0 into
 * sis_ram_764; the records are filled through that pointer, and then
 * $187BE OVERWRITES the cell with the matching long from
 * sis_lvl3_sel1. So the cell holds the first arm's table while the fill
 * runs and the second arm's table afterwards, which is what the rest of
 * the frame reads. A port that wrote only one of them would fill
 * correctly and leave the wrong table behind, or the reverse.
 *
 * THE FIRST 24 CODES COME FROM A TABLE AND THE REST THROUGH THE
 * POINTER. $1873C splits at $18, and the pointed-at table is indexed
 * from zero again, which is why the subtraction is there.
 *
 * $1BB28 IS CALLED BETWEEN TWO FIELDS, after the tile pair at +$4 and
 * +$5 and before the height at +$6. It reads the pair it was just
 * handed, so the order is not incidental; it also writes the published
 * cells, which the next record's fill does not depend on.
 *
 * DISARMING TELLS THE DISPLAY LIST ONLY ABOUT DETACHED RECORDS. $187DA
 * tests the delay word against -1, which is what a detached record holds,
 * and only those get $18F46. The clear that follows runs for all 36
 * either way, and it does NOT clear the index at +$0. */
void sis_enemy_arm(void)
{
    int8_t i;
    int8_t armed = 0;

    /* $186BE. */
    if (sis_level != 3) {
        return;
    }

    /* $186C8-$18706. */
    for (i = 0; (int16_t)i != (int16_t)sis_nslots; i++) {
        const struct sis_player_rec *s = &sis_slots[i];

        if (s->status == 1 && (s->region == 4 || s->region == 5)) {
            armed = 1;
        }
    }

    if (sis_ram_760 == 0 && armed) {
        /* $18714-$187C2. */
        int8_t pick = (int8_t)sis_rand(4);
        uint32_t sel = (uint32_t)((int16_t)pick << 2);

        sis_ram_764 = rd_be32(SIS_AT(SIS_LVL3_SEL0_ADDR + sel));

        for (i = 0; i != 0x24; i++) {
            struct sis_enemy_rec *e = &sis_enemyrec[i];

            e->index = (uint8_t)i;
            if (i < 0x18) {
                e->delay = (int16_t)rd_be16(
                    SIS_AT(SIS_LVL3_WORD2_ADDR
                           + (uint32_t)((int16_t)i * 2)));
            } else {
                e->delay = (int16_t)rd_be16(
                    SIS_AT(sis_ram_764
                           + (uint32_t)(((int32_t)i - 0x18) * 2)));
            }
            e->tile_x = (int8_t)*SIS_AT(SIS_LVL3_BYTE4_ADDR
                                        + (uint32_t)(int16_t)i);
            e->tile_y = (int8_t)*SIS_AT(SIS_LVL3_BYTE5_ADDR
                                        + (uint32_t)(int16_t)i);
            sis_publish_enemy(e);
            e->height = (int16_t)rd_be16(SIS_AT(SIS_LVL3_WORD6_ADDR
                                                + (uint32_t)((int16_t)i * 2)));
        }

        sis_ram_764 = rd_be32(SIS_AT(SIS_LVL3_SEL1_ADDR + sel));
        sis_ram_760 = 1;
    } else if (!armed && sis_ram_760 != 0) {
        /* $187D0-$18814. */
        for (i = 0; i != 0x24; i++) {
            struct sis_enemy_rec *e = &sis_enemyrec[i];

            if (e->delay == -1) {
                sis_mob_remove(0x29, (int32_t)(int16_t)(int8_t)e->index);
            }
            e->height = 0;
            e->tile_y = 0;
            e->tile_x = 0;
            e->delay = 0;
        }

        sis_ram_760 = 0;
    }
}

/* $1881C, tagged for tools/audit.py (FUN_0001881c).
 *
 * WHAT THE MARBLE FINDS UNDER IT. The same 36 records $186AC above
 * arms, read from the other end: a detached record is one whose delay is
 * -1, and this asks whether the marble is standing on one. Both gates
 * are the arm's: the level word at 3 and the latch byte $186AC owns, so
 * an unarmed level answers 0 without looking at a record.
 *
 * TWO TILE PAIRS, AND THEY ARE NOT THE SAME PAIR. $18840 reads the
 * published tile from the odd bytes of sis_tile_x and sis_tile_y, which
 * is where the point LAST QUERIED fell; $1884E shifts the saved
 * position at sis_save_x and sis_save_y right 19 and keeps a byte of
 * each, which is where the marble WILL BE. The outer test uses the
 * first and the inner the second, so a record can match the query and
 * not the destination. Taking either pair for the other collapses the
 * two arms into one.
 *
 * THE POSITION IS WRITTEN FOR EVERY MATCH, hit or miss: $1888C and
 * $18894 copy both saved longs into the record's +$C and +$10 before
 * either arm, so even the arm that does nothing else has moved the
 * marble to the saved point.
 *
 * THE LANDING ARM. A record that matches on the destination too, and
 * whose height equals the marble's whole ground word, lands it: +$8 to
 * $70000, the ground up by twelve whole units, both velocities halved
 * and kicked by $6000, the support state to 2 and cue $45.
 *
 * AND THE KICKS ARE NOT THE RANDOM'S, WHICH TOOK THE BOARD TO SETTLE.
 * $13A98 writes only the LOW WORD of D0: `move.w $4003A6,D0w` at
 * $13AA2, and nothing in it touches the high half. $188D4 and $188FA
 * then test the WHOLE LONG with `tst.l`. So each kick is decided by the
 * answer sitting in the low word of whatever the caller last left in
 * D0, which is:
 *
 *   - FOR THE FIRST DRAW, $FFFF in the high word, every time. $1886E
 *     is `moveq #-1,D0` at the head of each iteration, for the delay
 *     comparison, and $188AC overwrites only the low word with the
 *     record's height. A long with $FFFF up top is never zero, so the
 *     first kick is ALWAYS +$6000 and the first draw's answer is
 *     DISCARDED. The draw still happens: it advances the LFSR, and a
 *     port that skipped it would leave every later draw in the frame
 *     one step out of phase.
 *
 *   - FOR THE SECOND, the x velocity this arm just stored, because
 *     $188EE wrote it from D0. Its high word joins the second answer in
 *     the test, so a marble moving fast enough in x gets +$6000 in y
 *     whatever the draw says, and only a small x velocity lets the
 *     answer decide.
 *
 * THE ORACLE IS WHAT CAUGHT THIS. The first port read both kicks off
 * the answers, and the probe at frame 7658 disagreed by exactly $C000
 * on vel_x: the stock machine's D0 held $FFFF0000 after a draw that
 * answered zero. Nothing in the C could have shown it, and no host
 * group would have asked.
 *
 * THE BOUNCE ARM, which is everything else and is not a landing at all:
 * when the marble's ground sits within twelve units above the tile's
 * height, both velocities are negated and nothing else changes. $18942
 * is `cmp.l` against 12 with `ble`, so a difference of exactly twelve
 * does NOT bounce.
 *
 * THE ANSWER IS SET BY EITHER ARM and by the arm that does neither:
 * $18956 sets it for any record that matched the published tile. A port
 * that answered only on a landing would read as a near miss, and the
 * caller tests it. */
int32_t sis_enemy_land(struct sis_player_rec *rec)
{
    uint8_t found = 0;
    uint8_t tx;
    uint8_t ty;
    int8_t px;
    int8_t py;
    uint8_t i;

    if (sis_level != 3)
        return 0;
    if (sis_ram_760 == 0)
        return 0;

    tx = (uint8_t)sis_tile_x;
    ty = (uint8_t)sis_tile_y;
    px = (int8_t)((int32_t)sis_save_x >> 19);
    py = (int8_t)((int32_t)sis_save_y >> 19);

    for (i = 0; i != 0x24u; i++) {
        const struct sis_enemy_rec *e = &sis_enemyrec[i];

        if (e->delay != -1)
            continue;
        if (tx != (uint8_t)e->tile_x)
            continue;
        if (ty != (uint8_t)e->tile_y)
            continue;

        rec->pos_x.all = sis_save_x;
        rec->pos_y.all = sis_save_y;

        if (px == e->tile_x && py == e->tile_y
            && e->height == rec->ground.w.whole) {
            rec->unk_08.all = 0x70000u;
            rec->ground.all += 0xC0000u;
            {
                uint32_t vx;
                uint32_t seen;

                /* THE FIRST KICK IS NOT RANDOM. See the note above:
                 * the draw is taken, and discarded. */
                (void)sis_rand(2);
                vx = (uint32_t)(((int32_t)rec->vel_x.all >> 1) + 0x6000);
                rec->vel_x.all = vx;

                /* AND THE SECOND IS THE WHOLE LONG. The x velocity just
                 * stored is what the ROM left in D0, so its high word
                 * joins the answer in the test. */
                seen = (vx & 0xFFFF0000u) | (uint16_t)sis_rand(2);
                rec->vel_y.all =
                    (uint32_t)(((int32_t)rec->vel_y.all >> 1)
                               + (seen != 0u ? 0x6000 : -0x6000));
            }
            rec->support_state = 2;
            sis_sound_request(0x45);
        } else if ((int32_t)rec->ground.w.whole - (int32_t)e->height < 12) {
            rec->vel_x.all = (uint32_t)(-(int32_t)rec->vel_x.all);
            rec->vel_y.all = (uint32_t)(-(int32_t)rec->vel_y.all);
        }
        found = 1;
    }

    return found;
}

/* $18972, tagged for tools/audit.py (FUN_00018972).
 *
 * PROJECT A TYPE $29 RECORD TO THE SCREEN. The same isometric transform
 * $199D6 and $19E42 run for their own families, with ONE DIFFERENCE
 * THAT MATTERS: this family's position is two SIGNED BYTES of whole
 * tiles rather than a pair of fixed-point longs, so $18976 and $18982
 * scale each by eight on the way in.
 *
 * IT PUBLISHES BEFORE IT PROJECTS, and that is not incidental: the two
 * cells it writes are what every heightfield query reads, so a caller
 * that wants a height for this record gets one by calling this first.
 *
 * THE HALVING IS A SHIFT AND NOT A DIVIDE, and no vector can say so:
 * the two differ only on a negative odd sum, and both scaled tiles are
 * multiples of eight, so the sum is always even. $189A6 is an `asr.l`
 * and that is the only reason this is one. MEASURED.
 *
 * THE COLUMN IS COMPUTED FROM THE PUBLISHED Y AND THE UNSCALED X.
 * $18996 adds the published y to the x byte times -8, which is the same
 * value the published x holds negated; writing it from the published
 * pair says the same thing and keeps the two reads together. */
void sis_enemy_project(struct sis_enemy_rec *rec)
{
    int16_t col;
    int16_t row;

    sis_pub_x = (int16_t)(rec->tile_x * 8);
    sis_pub_y = (int16_t)(rec->tile_y * 8);

    col = (int16_t)((int16_t)(sis_pub_y - sis_pub_x) + 0x88);
    row = (int16_t)((int16_t)(rec->height + (int16_t)sis_camtotal + 0x54)
                    - (int16_t)(((int32_t)sis_pub_x + (int32_t)sis_pub_y) >> 1));

    rec->screen.all = ((uint32_t)(uint16_t)col << 16) | (uint32_t)(uint16_t)row;
}

/* THE ROW A DETACHING RECORD HAS TO BE INSIDE for the near sound table:
 * $18596 rejects a row below -$17 and $185A0 one above $E0, and outside
 * either the far table is used instead. */
#define SIS_ENEMY_SND_ROW_LO (-0x17)
#define SIS_ENEMY_SND_ROW_HI 0xE0

/* HOW THE THIRTY-SIX RECORDS SPLIT INTO THREE SOUND GROUPS: twelve each,
 * by index, which $184F0 and $184FA compare the loop counter against. */
#define SIS_ENEMY_GROUP 12

/* WHERE THE DETACH ANIMATION STARTS, planted when a countdown expires. */
#define SIS_ENEMY_SEQ_HEAD 0x21342u

/* $1844A, tagged for tools/audit.py (FUN_0001844a).
 *
 * RUN ALL THIRTY-SIX TYPE $29 RECORDS ONE FRAME. Two gates and then a
 * walk: level word 3 and the armed latch, both at $18450 and $1845A, and
 * nothing at all happens otherwise.
 *
 * EACH RECORD IS IN ONE OF TWO STATES, told apart by the SIGN of its
 * delay. A non-negative delay is a countdown; a negative one means the
 * record is detaching, and only -1 exactly does anything, every other
 * negative value being left alone.
 *
 * THE COUNTDOWN EXPIRING IS WHAT DETACHES A RECORD: the animation cursor
 * is planted at its head, the delay becomes -1, and the record is handed
 * to the display list. The -1 is written as TWO BYTES in the ROM
 * ($18480 and $18486), which is a word of $FFFF either way.
 *
 * THE DETACHING STATE ADVANCES THE CURSOR BY ONE LONG A FRAME and stops
 * when that long is -1: then the record leaves the display list and its
 * delay reloads from whichever table its id names. An id under 24 reads
 * the ROM table; at or over, the table the pointer at $400764 names,
 * indexed by the id LESS 24. Getting that bias wrong reads the right
 * table at the wrong place and still looks plausible, which is why the
 * differential takes both.
 *
 * THE PROJECTION RUNS FOR EVERY RECORD WHOSE DELAY IS -1 AFTER ALL THAT,
 * including the one that was just detached: $184C2's test is after both
 * arms, not inside either, so a record that expired this frame is
 * projected this frame. IT IS THEREFORE PROJECTED TWICE, the expiry arm
 * having called the projection already with the same record, and no
 * check can tell the second call from the first. The duplicate is kept
 * because it is what the 68010 does.
 *
 * BOTH TESTS ARE FOR -1 EXACTLY and neither is for "negative". A record
 * parked at -2 has its cursor left alone and is not projected, which is
 * the only thing separating the two readings.
 *
 * THE SOUNDS COME LAST AND THERE ARE AT MOST THREE. Each group of twelve
 * remembers the LOWEST-ADDRESSED record that detached in it, and only a
 * group that had one makes a sound. The coin flip is asked for
 * separately per group, so three groups firing draw three times from
 * $13A98 and not once. */
void sis_enemy_tick(void)
{
    struct sis_enemy_rec *lowest[SIS_ENEMY_SND_GROUPS];
    uint8_t i;
    uint8_t g;


    if (sis_level != 3u || sis_ram_760 == 0u) {
        return;
    }

    for (g = 0u; g != SIS_ENEMY_SND_GROUPS; g++) {
        lowest[g] = NULL;
    }

    for (i = 0u; i != SIS_ENEMYREC_COUNT; i++) {
        struct sis_enemy_rec *e = &sis_enemyrec[i];

        if (e->delay < 0) {
            if (e->delay == -1) {
                e->seq += 4u;
                if (at_u32(e->seq) == 0xFFFFFFFFu) {
                    sis_mob_remove(0x29, (int32_t)(int16_t)e->index);
                    if (e->index < SIS_ENEMY_DELAY_IDS) {
                        e->delay = (int16_t)sis_enemy_delay[1][e->index];
                    } else {
                        e->delay = (int16_t)at_u16(
                            at_u32(SIS_RAM_764_ADDR)
                            + (uint32_t)(((int16_t)e->index
                                          - SIS_ENEMY_DELAY_IDS) * 2));
                    }
                }
            }
        } else {
            e->delay = (int16_t)(e->delay - 1);
            if (e->delay < 1) {
                e->seq = SIS_ENEMY_SEQ_HEAD;
                e->delay = -1;
                sis_mob_add(0x29, (int32_t)(int16_t)e->index);
                /* TWO COMPARES AND NOT A DIVIDE. $184F0 and $184FA
                 * test the counter against 12 and 24; `i / 12` says the
                 * same thing and costs a 68010 divide to say it. */
                uint8_t band = i < SIS_ENEMY_GROUP
                                   ? 0u
                                   : (i < 2u * SIS_ENEMY_GROUP ? 1u : 2u);

                /* THE ADDRESS COMPARE IS THE ROM'S and it is redundant
                 * in the ROM too: the walk runs upward, so the first
                 * record a group finds is already its lowest. $184E2
                 * compares anyway, against a sentinel of $402000 above
                 * every record; a null stands for that sentinel here,
                 * the records ending at $401890. */
                if (lowest[band] == NULL || e < lowest[band]) {
                    lowest[band] = e;
                }
                sis_enemy_project(e);
            }
        }
        if (e->delay == -1) {
            sis_enemy_project(e);
        }
    }

    for (g = 0u; g != SIS_ENEMY_SND_GROUPS; g++) {
        if (lowest[g] != NULL) {
            int16_t row = lowest[g]->screen.w.row;
            uint8_t flip = (uint8_t)(int8_t)sis_rand(2);
            int far = row < SIS_ENEMY_SND_ROW_LO || row > SIS_ENEMY_SND_ROW_HI;

            sis_sound_request((int32_t)sis_enemy_snd[far ? 1 : 0][g][flip]);
        }
    }
}
