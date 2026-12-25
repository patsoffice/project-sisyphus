/* The type $0F records, level 5's birds: $19A40, which spawns them,
 * and $19E42, which projects one.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "birds.h"

#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h"
#include "sight.h"
#include "sndcue.h"

/* $19A40, tagged for tools/audit.py (FUN_00019a40).
 *
 * SPAWN UP TO TWO TYPE $0F RECORDS, one per pass. No arguments, no
 * answer.
 *
 * THE TYPE $0F RECORDS ARE LEVEL 5'S BIRDS, watched on the board from
 * frame 10737 of all_levels, where the ten records' projected columns
 * sit on the sprites to the pixel. $19BAA holds the whole type behind
 * the level word being 4 and calls this only while $400762 is set and
 * the frame counter is a multiple of 8; $144E4 sets that byte when the
 * scroll crosses into course rows 3 through 27. So the five candidates
 * are PERCHES over one stretch of one level: a bird leaves one at the
 * tile center with vel_y -4.0 and a fixed altitude, climbs while
 * $19BAA alternates flap and glide, and bursts when the terrain ahead
 * rises above it. Nothing reads these records but this routine,
 * $19BAA, $19E42, $1B12A's box and $26F3E's draw, so a bird cannot
 * touch the marble. docs/record-format.md carries the evidence.
 *
 * TWO PASSES AND THE PASS NUMBER IS THE CROWDING BUDGET. $19A96
 * compares the count of live records already in a candidate's tile
 * COLUMN against the pass number and moves on if the count is greater,
 * so pass 0 will only use an empty column and pass 1 will accept a
 * column that already holds one. That is the whole of what the outer
 * loop does: it is not two tries at the same thing.
 *
 * FIVE CANDIDATES, IN PRIORITY ORDER, and the first that passes wins:
 * $19B8C jumps past the candidate loop entirely once a record is
 * placed. The table is sis_birdspawn and the sound is sis_birdsound at
 * the SAME index, which is why the two tables are one fact.
 *
 * THE SECOND PASS'S EXTRA RULE IS SIGNED AND NOT ABSOLUTE. With exactly
 * one record in the column, $19AC8 takes the candidate's y less that
 * record's, and $19ACE requires at least 4. A candidate ABOVE the
 * existing record fails however far above it is, because the difference
 * is negative. An absolute distance is the natural reading of "keep
 * them apart" and it is not what the ROM computes.
 *
 * THE COLUMN SCAN REMEMBERS ONLY THE FIRST MATCH. $19A80 stores the
 * index only while the count is below 2, so with two records in a
 * column the stored index is the first one's.
 *
 * THAT GUARD CANNOT BE OBSERVED AND IS TRANSCRIBED ANYWAY. The stored
 * index is read only when the count is exactly 1, and at a count of 1
 * the guard cannot have fired; at a count of 2 the budget rejects the
 * candidate in both passes, so nothing reads it. Dropping it, so the
 * LAST match is kept, was tried as a break and every group passed.
 * It stays because it is the ROM's instruction, not because a check
 * here covers it.
 *
 * THE SAME IS TRUE OF THE FULL-ARRAY EXIT. $19AF0 leaves the whole
 * routine rather than the pass, and with two passes those are the same
 * thing: break out of the candidate loop instead and the second pass
 * finds the array still full, places nothing, and returns. That break
 * was tried too, and also changes nothing observable. It is written as
 * the ROM writes it so that a reader comparing the two sees the same
 * control flow, not because it could be caught.
 *
 * A FULL ARRAY ENDS THE WHOLE ROUTINE, not the pass: $19AF0 branches to
 * the epilogue, so a second pass is not attempted. */
void sis_bird_spawn(void)
{
    int8_t pass;

    for (pass = 0; pass < 2; pass++) {
        int8_t cand;

        for (cand = 0; cand != SIS_BIRDSPAWN_COUNT; cand++) {
            int8_t tx = (int8_t)sis_birdspawn[cand][0];
            int8_t ty = (int8_t)sis_birdspawn[cand][1];
            int8_t here = 0;    /* D3, live records in this column */
            int8_t first = 0;   /* the local at (-1,A6) */
            int8_t i;
            struct sis_bird_rec *slot;

            /* $19A66-$19A94. */
            for (i = 0; i != 10; i++) {
                const struct sis_bird_rec *r = &sis_birdrec[i];

                if (r->status != 1) {
                    continue;
                }
                if ((int16_t)tx != (int16_t)(r->pos_x.w.whole >> 3)) {
                    continue;
                }
                here = (int8_t)(here + 1);
                if (here < 2) {
                    first = i;
                }
            }

            /* $19A96. */
            if (here > pass) {
                continue;
            }

            /* $19A9C-$19ACE. */
            if (here == 1) {
                const struct sis_bird_rec *r =
                    SIS_AS_CONST(struct sis_bird_rec,
                                 rd_be32(SIS_AT(SIS_EXTAB_T0F_ADDR
                                                + (uint32_t)((int32_t)first
                                                             * 4))));

                if ((int32_t)ty - ((int32_t)r->pos_y.w.whole >> 3) < 4) {
                    continue;
                }
            }

            /* $19AD2-$19AF0. The first record that is not live, and a
             * full array returns rather than trying the next pass. */
            for (i = 0; i != 10; i++) {
                if (sis_birdrec[i].status != 1) {
                    break;
                }
            }
            if (i == 10) {
                return;
            }
            slot = &sis_birdrec[i];

            /* $19AF4-$19B52. The two positions are the tile's CENTER:
             * a coordinate left by $13 is (tile * 8) in the whole word,
             * and $40000 adds the four that centers it. */
            slot->status = 1;
            slot->mode = 1;
            slot->pos_x.all = (uint32_t)(((int32_t)tx << 0x13) + 0x40000);
            slot->pos_y.all = (uint32_t)(((int32_t)ty << 0x13) + 0x40000);
            slot->ground.all = 0x3FD80000u;
            slot->unk_24 = 0;
            slot->unk_1b = 0;
            slot->unk_25 = 8;
            slot->anim = SIS_BIRDANIM_ADDR;
            slot->vel_y.all = 0xFFFC0000u;

            /* $19B54-$19B88. */
            sis_bird_project(slot);
            sis_mob_add(0x0F, (int32_t)(int16_t)(int8_t)slot->index);
            sis_sound_request((int32_t)sis_birdsound[cand]);
            break;
        }
    }
}

/* $19E42, tagged for tools/audit.py (FUN_00019e42).
 *
 * PROJECT ONE BIRD AND DECIDE WHETHER IT CASTS A SHADOW. $19A40 calls
 * it on every record it places, before the display list is told, and
 * $19BAA calls it on every live record as it moves.
 *
 * THE PROJECTION IS $1B9CC'S, to the constant: $19E66 adds $88 to
 * `y - x` for the column and $19E78 adds $54 to the height for the row
 * before taking off half the sum of the axes. What this one does NOT
 * do is the class nudge or the trail, so it is not that routine with an
 * argument; the shared part is four instructions long and spelling it
 * out here is what the ROM does.
 *
 * THE HALF IS TAKEN ON A LONG. $19E7E and $19E82 widen both axes before
 * the add, so a pair that would overflow a word is still halved
 * correctly, and the `asr.l` keeps the sign.
 *
 * THREE TILE COLUMNS AND A ROW BOUND is the whole of the condition:
 * $39, $31 and $29, which is every eighth column, with the row at $34
 * or beyond. The comparisons are on BYTES taken from the axis words
 * shifted down three, and $19ED2's `blt` makes the row test SIGNED.
 * Everywhere else the record's sight triples are cleared instead, so
 * the bird that is not over that stretch casts nothing.
 */
void sis_bird_project(struct sis_bird_rec *rec)
{
    int16_t col;
    int16_t row;
    int8_t tx;
    int8_t ty;
    uint8_t i;

    sis_pub_x = rec->pos_x.w.whole;
    sis_pub_y = rec->pos_y.w.whole;

    col = (int16_t)(sis_pub_y - sis_pub_x + 0x88);
    row = (int16_t)(sis_h97e + rec->ground.w.whole + 0x54);
    row = (int16_t)(row - (int16_t)(((int32_t)sis_pub_x
                                     + (int32_t)sis_pub_y) >> 1));

    /* ONE LONG, AS $19EA2 WRITES IT: the column assembled into the high
     * half and the row into the low. */
    rec->screen.all = ((uint32_t)(uint16_t)col << 16)
                      | (uint32_t)(uint16_t)row;

    tx = (int8_t)(rec->pos_x.w.whole >> 3);
    ty = (int8_t)(rec->pos_y.w.whole >> 3);

    if ((tx == 0x39 || tx == 0x31 || tx == 0x29) && ty >= 0x34) {
        sis_sight((struct sis_mob_head *)(void *)rec, 3);
        return;
    }

    for (i = 0; i != 3; i++) {
        rec->sight[i].first = 0;
    }
}
