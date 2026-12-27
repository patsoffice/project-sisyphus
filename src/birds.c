/* The type $0F records, level 5's birds: $19A40, which spawns them,
 * and $19E42, which projects one.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "birds.h"

#include "display_mob.h"
#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"
#include "rng.h"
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

/* THE CATCH BOX, four literal offsets rather than a table: $19DBE and
 * $19DCA bracket the published x within six either way, and $19DD8 and
 * $19DE4 bracket the y from four below to eight above. It is NOT
 * centered on the bird, and the asymmetry is the point: a bird hangs
 * above the square it can reach. */
#define SIS_BIRD_CATCH_W 6
#define SIS_BIRD_CATCH_DOWN 4
#define SIS_BIRD_CATCH_UP 8

/* THE FRAME A CAUGHT BIRD ANIMATES, written as a literal long at
 * $19DF6, as the spawn's $224CA is: there is no table and no index. */
#define SIS_BIRD_CATCH_ANIM 0x22546u

/* $19D94, tagged for tools/audit.py (FUN_00019d94).
 *
 * HAS A BIRD CAUGHT THE MARBLE? Walk the ten birds, and the first one
 * that is both free to act and standing over the published position
 * takes it: the bird goes into its catch animation and the player is put
 * into mode $B with a countdown.
 *
 * LEVEL 4 AND NOTHING ELSE, as in $1912C: $19D98 is a WORD compare
 * against the zero-based level cell.
 *
 * THE POSITION IT TESTS IS THE PUBLISHED ONE, not the record's.
 * $19DBE reads sis_pub_x and $19DD8 sis_pub_y, which are the cells the
 * caller's own projection left behind, so this reads where the marble
 * was last PUT rather than where its record says it is. A port that
 * took the position out of the player record would agree wherever the
 * two happen to match.
 *
 * A BIRD QUALIFIES ON NONZERO AND ON MODE ZERO. $19DAC is `tst.b` on
 * the status, unlike $19A40's `cmpi.b #1` on the same field, and
 * $19DB4 requires the mode to be exactly 0: a bird already in its catch
 * animation cannot catch again. The differential's 26 vectors all
 * staged their birds at exactly 1, where the two readings agree, and a
 * port testing for 1 passed every one of them: h6 stages a 2 and an $FF
 * either side of a dead record now.
 *
 * THESE RECORDS WERE CALLED HOLES. The port this replaces named them
 * that and lived in src/slots.c; $4019F8 is sis_birdrec in recmap.h,
 * from Atari's own type table, and the four fields written below are
 * the four a bird spawn writes at $19B3A, $19B36, $19B3E and $19B44.
 * The name was an invention like `foe` and `ghost` before it.
 *
 * AND THE WALK DOES NOT STOP. $19E2E runs the counter to ten whatever
 * happened, so two birds over the same square both animate and the
 * player's mode is written twice with the same value. Breaking out
 * early would be the natural thing to write and would differ.
 *
 * THE BIRD'S OWN +$25 BECOMES 4, where a spawn writes 8. */
void sis_bird_catch(struct sis_player_rec *rec)
{
    uint8_t i;

    if (sis_level != 4u)
        return;

    for (i = 0; i != SIS_BIRDREC_COUNT; i++) {
        struct sis_bird_rec *bird = &sis_birdrec[i];
        int16_t bx = bird->pos_x.w.whole;
        int16_t by = bird->pos_y.w.whole;

        if (bird->status == 0u || bird->mode != 0u)
            continue;

        if ((int16_t)(bx - SIS_BIRD_CATCH_W) <= sis_pub_x
            && sis_pub_x < (int16_t)(bx + SIS_BIRD_CATCH_W)
            && (int16_t)(by - SIS_BIRD_CATCH_DOWN) <= sis_pub_y
            && sis_pub_y < (int16_t)(by + SIS_BIRD_CATCH_UP)) {
            bird->mode = 2u;
            bird->anim = SIS_BIRD_CATCH_ANIM;
            bird->unk_25 = 4u;
            bird->unk_24 = 0u;
            rec->mode = 0x0Bu;
            rec->countdown = 0x66u;
            sis_sound_request(0x3E);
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
    row = (int16_t)((int16_t)sis_camtotal + rec->ground.w.whole + 0x54);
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

/* $19BAA, tagged for tools/audit.py (FUN_00019baa).
 *
 * THE PER-FRAME WALK OF ALL TEN BIRD RECORDS, and the routine that
 * holds the whole type behind the level word: $19BB0 compares $400394
 * against 4 and returns, so on any other level this costs a word
 * compare and nothing happens. Its one caller is $10FFE.
 *
 * ONE SPAWN EVERY EIGHTH FRAME WHILE THE GATE IS OPEN. $19BBA tests
 * $400762, which $144E4 sets over course rows 3 through 27, and
 * $19BC2 masks the frame counter with 7, so the two together are what
 * meter the birds onto the course.
 *
 * TWO ANIMATION ENDINGS AND THE MODE DECIDES WHICH. A record steps its
 * script by one entry whenever its own counter reaches its rate, and
 * when the step lands on the terminator the record either goes back to
 * the flight script ($224D6, mode anything but 2) or is removed
 * ($18F46, mode 2). THE MODE IS ALSO THE MOVEMENT GATE three
 * instructions later, which is what makes a bursting bird stop in the
 * air: $19CF2 skips the position update for any mode but 0.
 *
 * THE FLAP AND THE GLIDE ARE ONE BRANCH, taken when the record's own
 * countdown reaches zero. $19C74 asks whether the velocity is the slow
 * one, -2.0, and if it is AND nothing is below this bird, the record
 * switches to -4.0 with a rate of 1; otherwise back to -2.0 with a rate
 * of 4. So a bird alternates by itself and a crowded one is held at the
 * slow rate: the scan at $19C1E is what "nothing below" means, and it
 * is NOT a proximity test. It accepts any other live record in the same
 * tile column, however far down the course, and the first one it finds
 * ends the scan.
 *
 * THE RECORD IS ITS OWN EXCLUSION. $19C1E compares the pointers, not
 * the indices, which is why the scan can start at the first record
 * rather than skipping to the one after this.
 *
 * THE BURST IS THE GROUND CATCHING UP. $19D06 publishes the bird's own
 * point and $19D10 asks $1CC62 for the height there, and when that is
 * ABOVE the record's stored ground the bird is put back at the start of
 * the step it just took, rounded down to a whole four units by
 * $19D20's `andi.l #$FFFC0000`, and handed the burst script.
 *
 * THE SOUND IS NOT THE BURST'S. $19D4C fires $59 only on the frame the
 * burst begins, and only when the bird is on screen: a tile column
 * below $35 and a projected row inside 0 to $EF. $19D58's `asr.w` makes
 * the column test signed and $19D6A's `blt` the row's, so a bird whose
 * projection went negative is silent rather than loud.
 */
void sis_bird_tick(void)
{
    uint8_t i;

    if (sis_level != 4u) {
        return;
    }

    if (sis_planter_gate[0] != 0u && (sis_ram_010 & 7u) == 0u) {
        sis_bird_spawn();
    }

    for (i = 0; i != SIS_BIRDREC_COUNT; i++) {
        struct sis_bird_rec *rec = &sis_birdrec[i];
        int8_t burst = 0;

        /* $19BDE. Nonzero, where the spawn's own scan wants exactly 1. */
        if (rec->status == 0u) {
            continue;
        }

        rec->unk_24 = (uint8_t)(rec->unk_24 + 1u);
        if ((int8_t)rec->unk_25 <= (int8_t)rec->unk_24) {
            rec->unk_24 = 0;
            rec->anim += 4u;

            if (rd_be32(SIS_AT(rec->anim)) == 0xFFFFFFFFu
                && rec->mode != 2u) {
                int8_t alone = 1;
                uint8_t j;

                for (j = 0; j != SIS_BIRDREC_COUNT; j++) {
                    const struct sis_bird_rec *other = &sis_birdrec[j];

                    if (other != rec && other->status == 1u
                        && other->pos_x.w.whole == rec->pos_x.w.whole
                        && other->pos_y.w.whole < rec->pos_y.w.whole) {
                        alone = 0;
                        break;
                    }
                }

                rec->anim = SIS_BIRDFLAP_ADDR;
                rec->mode = 0;

                if (rec->unk_1b != 0u) {
                    rec->unk_1b = (uint8_t)(rec->unk_1b - 1u);
                }

                if (rec->unk_1b == 0u) {
                    if (rec->vel_y.all == 0xFFFE0000u && alone != 0) {
                        rec->unk_25 = 1;
                        rec->vel_y.all = 0xFFFC0000u;
                        rec->unk_1b = (uint8_t)(sis_rand(2) + 4);
                    } else {
                        rec->unk_25 = 4;
                        rec->vel_y.all = 0xFFFE0000u;
                        rec->unk_1b = (uint8_t)(sis_rand(2) + 1);
                    }
                }
            } else if (rd_be32(SIS_AT(rec->anim)) == 0xFFFFFFFFu
                       && rec->mode == 2u) {
                rec->status = 0;
                sis_mob_remove(0x0F, (int32_t)(int8_t)rec->index);
            }
        }

        /* $19CF2. */
        if (rec->mode == 0u) {
            uint32_t was = rec->pos_y.all;

            rec->pos_y.all += rec->vel_y.all;

            /* The bird record's position triple sits where the player
             * record's does, which SIS_MOB_HEAD_AGREES(sis_bird_rec)
             * asserts; actor.c reaches this entry the same way. */
            sis_publish_point(
                (const struct sis_player_rec *)(const void *)rec);

            if ((int32_t)sis_ground(1) > (int32_t)rec->ground.all) {
                rec->pos_y.all = was & 0xFFFC0000u;
                rec->anim = SIS_BIRDBURST_ADDR;
                rec->unk_24 = 0;
                rec->unk_25 = 1;
                rec->mode = 2;
                burst = 1;
            }
        }

        sis_bird_project(rec);

        if (burst != 0
            && (int16_t)(rec->pos_x.w.whole >> 3) < 0x35
            && rec->screen.w.row >= 0
            && rec->screen.w.row < 0xF0) {
            sis_sound_request(0x59);
        }
    }
}
