/* $1924E: the marble squashing level 5's creatures.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See squash.h for the argument, and docs/record-format.md for what the
 * nine records are and where their kinds come from.
 */

#include <stdint.h>

#include "squash.h"

#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "score.h"
#include "sndcue.h"

/* THE TWO SPLAT FRAMES, which are ROM addresses and not table entries.
 * $19302 and $19322 store them as literal longs, one per kind, so there
 * is no table to transcribe and no index to get wrong: a type 8 keeps
 * whatever frame it was animating. */
#define SIS_SQUASH_ANIM9 0x21EFEu
#define SIS_SQUASH_ANIM7 0x21F7Au

/* $1924E, tagged for tools/audit.py (FUN_0001924e).
 *
 * THE SQUASH, AND IT RUNS ON ONE LEVEL. $19256 tests the level word
 * against 4 and $19262 the player's region byte against 1, and either
 * failing returns at once: the nine creatures live on level 5 and in
 * the band the region byte names, so most calls do nothing at all.
 *
 * THE PUBLISHED POINT IS THE MARBLE'S, NOT THE RECORD'S. $19292 and
 * $192B0 read sis_pub_x and sis_pub_y rather than anything off the
 * player, which is what lets one routine serve whichever record the
 * caller last published. That is also why the port reads the cells and
 * not rec->pos_x: they are not the same number at this point in the
 * frame, and taking the record's own position would compare the marble
 * against itself.
 *
 * THE THRESHOLD IS STRICT AND UNSIGNED. $192D4 and $192DE are `bls` on
 * the threshold against each distance, so a distance EQUAL to the
 * threshold leaves the creature alone: 4 means three or less, and the 5
 * a type 7 gets means four or less. Reading either as `<=` widens every
 * creature's hit box by a tile and is what group P's pairs at 3/4 and
 * 4/5 catch.
 *
 * THE DISTANCE IS A WORD ABS AND THE ROM TAKES IT THE LONG WAY ROUND.
 * $192A2 through $192A8 clear a long, move the signed word in, and
 * negate the LONG, which leaves the low word holding the magnitude: the
 * same answer a word negate would give, by a route that cannot overflow
 * on $8000. The comparison that follows is on the word.
 *
 * WHAT THE SQUASH PAYS. The record stops: mode 2 and both velocity
 * longs cleared, in the ROM's order, +$04 before +$00. Then $194BA
 * folds it, a kind picks a splat frame and a cue, the player's clock
 * gains three seconds, and the award and the 500 points go through the
 * two score routines this file already shares a build with.
 *
 * THE KIND LADDER HAS NO ELSE FOR 8. $192F8 tests 9, $1931A tests 7,
 * and the fall-through raises cue $5A without touching `anim`, so a
 * type 8 keeps animating whatever it held. A port that gave 8 a frame
 * of its own would look tidier and would be wrong. */
void sis_t789_squash(struct sis_player_rec *rec)
{
    uint8_t i;

    if (sis_level != 4)
        return;
    if (rec->region != 1)
        return;

    for (i = 0; i != SIS_T789REC_COUNT; i++) {
        struct sis_t789_rec *t = &sis_t789rec[i];
        uint16_t thr;
        int16_t d;
        uint16_t adx;
        uint16_t ady;

        if (t->status == 0)
            continue;
        if (t->mode == 2)
            continue;

        thr = t->kind == 7 ? 5u : 4u;

        d = (int16_t)(sis_pub_x - t->pos_x.w.whole);
        adx = (uint16_t)(d < 0 ? -(int32_t)d : (int32_t)d);
        d = (int16_t)(sis_pub_y - t->pos_y.w.whole);
        ady = (uint16_t)(d < 0 ? -(int32_t)d : (int32_t)d);

        if (thr <= adx)
            continue;
        if (thr <= ady)
            continue;

        t->mode = 2;
        wr_be32(&t->res_00[4], 0);
        wr_be32(&t->res_00[0], 0);
        sis_rom_194ba(t);

        if (t->kind == 9) {
            t->anim = SIS_SQUASH_ANIM9;
            sis_sound_request(0x5C);
        } else if (t->kind == 7) {
            t->anim = SIS_SQUASH_ANIM7;
            sis_sound_request(0x5B);
        } else {
            sis_sound_request(0x5A);
        }

        rec->bonus_units = (uint16_t)(rec->bonus_units + 3u);
        sis_award(rec, 0x0E);
        sis_score_add(rec, 500);
    }
}
