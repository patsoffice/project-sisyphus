/* The two type $02 marble records: $15A12, the spawn on a region move,
 * $1599A, the free record it asks for, and $159D8, the path test that
 * goes with it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "marble.h"

#include "heightfield.h"
#include "display_mob.h"
#include "screenpos.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "score.h"  /* sis_award, the sequence the players arm runs */
#include "sight.h"  /* sis_gate, $158F6's third tail call */
#include "anim.h"   /* sis_anim_step, its status-2 head */
#include "speed.h"  /* sis_roll_steer, $15984 in its tail, and
                      sis_retarget, $160D4, which it calls twice */
#include "roll.h"  /* sis_roll_frame, the shell the dispatch tail-calls */

/* A spawn entry, eight bytes, as sis_marbspawn's per-level lists hold
 * them. $FF in the first byte ends a list. */
#define SIS_MARBSPAWN_STEP 8
#define SIS_MARBSPAWN_LO 0
#define SIS_MARBSPAWN_HI 1
#define SIS_MARBSPAWN_PATH 2
#define SIS_MARBSPAWN_REGION 6

/* $1599A, tagged for tools/audit.py (FUN_0001599a).
 *
 * THE FIRST RECORD NOT IN PLAY, or -1 when both are. $15A12 calls it
 * once per spawn entry and gives up on the whole list when it answers
 * -1, so "free" here means only that the liveness byte is zero.
 *
 * IT IS THE LAST MATCH AND NOT THE FIRST. The walk keeps going after it
 * finds one, so record 1 overwrites record 0's answer: with both free
 * the caller gets record 1. The loop could have stopped and does not,
 * which is visible at $159CA, where the free arm falls into the
 * increment rather than branching out.
 *
 * IT READS THE POINTERS AND NOT THE STRIDE. $159A8 loads $1EFFE and
 * indexes it by four, so the two records come out of type $02's entry
 * table in ROM, while $159D8 four instructions later walks the same two
 * from $4009A4 by adding $7C. Both reach the same records today. The
 * table is what this one is written from.
 */
uint32_t sis_marble_free(void)
{
    uint32_t answer = 0xFFFFFFFFu;
    uint8_t i;

    for (i = 0; i != SIS_MARBREC_COUNT; i++) {
        uint32_t at = rd_be32(SIS_AT(SIS_EXTAB_T2_ADDR
                                     + (uint32_t)i * 4u));

        if (SIS_AS_CONST(struct sis_marble_rec, at)->status == 0) {
            answer = at;
        }
    }

    return answer;
}

/* $159D8, tagged for tools/audit.py (FUN_000159d8).
 *
 * IS THIS ENTRY'S PATH ALREADY SPOKEN FOR? One if a record in play
 * holds it at +$72, zero otherwise, and $15A12 passes the entry by on
 * the one. The record's OTHER copy of the path, at +$6E, is not what is
 * compared: the spawn writes both and whatever advances a marble along
 * its waypoints moves +$6E, which is why the test is against the copy
 * that stays put.
 *
 * IT STOPS AT THE FIRST MATCH, where $1599A beside it does not, and the
 * answer is a byte widened twice at $15A08.
 *
 * IT WALKS THE BASE AND NOT THE TABLE. $159E0 is
 * `movea.l #$004009A4,A1` with `adda.l #$7C` at $159FE, so this one
 * reaches the records by stride where $1599A reads type $02's entry
 * table for the same pair. Both are the ROM's and the port keeps each
 * as it is: sis_marbrec here, the table there.
 */
int32_t sis_marble_path_taken(const uint8_t *entry)
{
    uint32_t path = rd_be32(&entry[SIS_MARBSPAWN_PATH]);
    uint8_t i;

    for (i = 0; i != SIS_MARBREC_COUNT; i++) {
        const struct sis_marble_rec *rec = &sis_marbrec[i];

        if (rec->status != 0 && rec->path_start == path) {
            return 1;
        }
    }

    return 0;
}

/* $15BD0, tagged for tools/audit.py (FUN_00015bd0).
 *
 * TWO INDEPENDENT ARMS AND A FLAG EACH, which is why the name here is
 * ours rather than the ROM's: `kill` takes the marble out of play and
 * off the display list, `players` runs sequence 3 on every player that
 * is neither dead nor in state 2, and the seven call sites use all
 * three combinations. $15A12 asks for the kill alone; $1BC88 and
 * $25C74 ask for the players alone and the record they pass is never
 * read; $121B8, $1CD00 and $29CCE ask for both.
 *
 * THE RECORD IS A MARBLE IN EVERY CALLER THAT SETS `kill`, and the ROM
 * says so rather than the callers: $15BF2 pushes a literal 2 as the
 * type for $18F46, so the record whose index goes with it is a type $02
 * record. The port takes that type instead of a head.
 *
 * THE INDEX IS SIGNED. $15BE8 widens the byte at +$19 through `ext.w`
 * and `ext.l`, so an index past $7F reaches $18F46 as a negative long,
 * which is the same widening $15A12 uses on the same field.
 *
 * STATE 2 IS SPARED ALONG WITH THE DEAD. $15C0C tests for 2 and $15C14
 * for zero, in that order, and both skip; every other state gets the
 * call. The loop bound is the cell at $400396 and not the array's two,
 * compared as a word against a byte counter widened at $15C36.
 */
void sis_marble_despawn(struct sis_marble_rec *rec, int32_t players,
                        int32_t kill)
{
    uint16_t i;

    if ((int8_t)kill != 0) {
        rec->status = 0;
        sis_mob_remove(2, (int32_t)(int16_t)(int8_t)rec->index);
    }

    if ((int8_t)players == 0) {
        return;
    }

    for (i = 0; i != sis_nslots; i++) {
        struct sis_player_rec *p = &sis_slots[i];

        if (p->status != 2 && p->status != 0) {
            sis_award(p, 3);
        }
    }
}

/* $15A12, tagged for tools/audit.py (FUN_00015a12).
 *
 * A MOVE BETWEEN TWO REGIONS, `from` and `to`, each a byte. Two passes
 * that share nothing but those: the first spawns marbles the move has
 * brought into play, the second tells the ones already live that it
 * happened.
 *
 * THE SPAWN LIST IS PER LEVEL AND ITS ENTRIES ARE RANGES. Each entry
 * names a low and a high region byte, and it fires when `to` is one of
 * the two AND `from` is outside the range: arriving at an edge of the
 * range from outside it. $15A66's pair of branches is that test and it
 * is EXCLUSIVE at both ends, `blt` to accept below and `ble` to reject
 * at or below the high byte.
 *
 * ALLOCATION IS TRIED BEFORE THE ENTRY IS TESTED, which matters because
 * there are only two records: $15A38 calls the allocator for EVERY
 * entry and gives up on the whole list the first time it answers -1,
 * even for entries that would not have fired. A port that tested first
 * and allocated after would keep walking a list the ROM abandons.
 *
 * THE RECORD IS LEFT HOLDING THE SAME POINTER TWICE, at +$6E and +$72,
 * and one path is singled out by its address: a record whose path is
 * sis_marbpath_26e has its high bound lowered by $10. Nothing else in
 * the routine treats any path specially.
 *
 * THE TWO PUBLISHED CELLS ARE POISONED FIRST. $15ADA writes -1 to both
 * before calling $1BAB2, which is what makes that call's answer the
 * record's own rather than whatever the last caller left: the cells are
 * global and the call reads them back.
 *
 * THE SECOND PASS IS NOT THE FIRST ONE'S INVERSE. It compares the move
 * against the bounds a LIVE record stored, with `from` equal to a bound
 * and `to` strictly past it on the far side, and the two arms are not
 * symmetric: the low bound wants `to` below it, the high bound wants
 * `to` above. A record whose bounds the move did not cross is left
 * alone. */
void sis_marble_spawn(int32_t from, int32_t to)
{
    int8_t a = (int8_t)from;
    int8_t b = (int8_t)to;
    uint32_t at;
    int8_t i;

    at = rd_be32(SIS_AT(SIS_MARBSPAWN_ADDR
                        + (uint32_t)((int16_t)(uint16_t)sis_level * 4)));

    for (; *SIS_AT(at) != 0xFFu; at += SIS_MARBSPAWN_STEP) {
        const uint8_t *entry = SIS_AT(at);
        int8_t lo = (int8_t)entry[SIS_MARBSPAWN_LO];
        int8_t hi = (int8_t)entry[SIS_MARBSPAWN_HI];
        uint32_t slot = sis_marble_free();
        struct sis_marble_rec *rec;
        uint32_t path;
        const uint8_t *pair;
        int8_t j;

        /* IT ANSWERS AN ADDRESS OR -1, so the wrapper hands back the
         * long the ROM returns rather than a pointer: $15A42's compare
         * is against -1, which is not a pointer value a host build can
         * form by taking the image's base plus an offset. */
        if (slot == 0xFFFFFFFFu) {
            return;
        }
        rec = SIS_AS(struct sis_marble_rec, slot);
        if (sis_marble_path_taken(entry) != 0) {
            continue;
        }
        if (b != lo && b != hi) {
            continue;
        }
        if (a >= lo && a <= hi) {
            continue;
        }

        path = rd_be32(&entry[SIS_MARBSPAWN_PATH]);
        rec->path = path;
        rec->path_start = path;
        rec->region = entry[SIS_MARBSPAWN_REGION];
        rec->bound_lo = (int16_t)lo;
        rec->bound_hi = (int16_t)hi;
        if (rec->path_start == SIS_MARBPATH_26E_ADDR) {
            rec->bound_hi = (int16_t)(rec->bound_hi - 0x10);
        }

        pair = SIS_AT(path);
        rec->pos_x.all = (uint32_t)(((int32_t)(int8_t)pair[0] << 0x13)
                                    + 0x40000);
        rec->pos_y.all = (uint32_t)(((int32_t)(int8_t)pair[1] << 0x13)
                                    + 0x40000);

        sis_tile_y = 0xFFFFu;
        sis_tile_x = 0xFFFFu;
        /* THE CAST IS THE ROM'S OWN ARGUMENT. $1BAB2 and $1B9CC reach
         * only the head, which SIS_MOB_HEAD_AGREES already checks both
         * records share, and the ROM hands them a marble at $15AE8 and
         * $15B4E through the same two `jsr`s a player goes through. The
         * ports declare a player because every other caller passes one;
         * naming the head in their prototypes instead is a change to
         * five call sites and their groups, not to this routine. */
        sis_query_point((const struct sis_player_rec *)(const void *)rec);
        rec->ground.all = sis_ground(0);

        rec->unk_6c = -1;
        rec->vel_y.all = 0;
        rec->vel_x.all = 0;
        rec->status = 1;
        rec->support_state = 0;
        rec->mode = 0x20;
        rec->trail[1].all = 0;
        rec->trail[0].all = 0;
        rec->effect_on = 0;
        rec->drag = 0;
        rec->cls = 0;

        for (j = 0; j != 5; j++) {
            rec->sight[j].first = 0;
        }

        sis_screen_track((struct sis_player_rec *)(void *)rec, 0);
        sis_mob_add(2, (int32_t)(int16_t)(int8_t)rec->index);
    }

    for (i = 0; i != 2; i++) {
        struct sis_marble_rec *rec = &sis_marbrec[i];

        if (rec->status == 0) {
            continue;
        }
        if (!(((int16_t)a == rec->bound_lo && (int16_t)b < rec->bound_lo)
              || ((int16_t)a == rec->bound_hi
                  && rec->bound_hi < (int16_t)b))) {
            continue;
        }

        sis_marble_despawn(rec, 0, 1);
    }
}

/* $158F6, tagged for tools/audit.py (FUN_000158f6).
 *
 * ONE MARBLE RECORD, DISPATCHED. $158CC is its only caller and hands
 * it each of the two records in turn, so everything below is per
 * record and a dead one costs the status test alone.
 *
 * TWO COUNTDOWNS AND THEY ARE NOT THE SAME SHAPE. The word at +$6C
 * decrements only while POSITIVE, which is what makes $15AFA's -1 a
 * disabled counter rather than a counter about to wrap; the byte at
 * +$56 decrements only while NONZERO and is then tested again, so a
 * record arriving with it already clear fires the retarget on this
 * call rather than the next. Both end at $160D4, and the first is
 * additionally gated on mode $21 or $22.
 *
 * THE MODE-$24 ARM FALLS INTO THE COMMON TAIL either way: $15946
 * branches to it when the drag byte is still set and $15952 jumps to
 * it after the retarget. Only the status-2 arm returns early, and it
 * is reached only when the mode is NOT $24.
 *
 * WHAT $1B9CC IS HANDED SECOND IS THE STACK, not an argument Atari
 * wrote. $15964 pushes the record and $1595C's push of the same
 * record is still below it, so the long at $8(SP) is the record's own
 * address and the routine reads its low byte: $A4 or $20 for the two
 * marbles. The port passes that address rather than a flag, because
 * that is what the byte is. */
void sis_marble_dispatch(struct sis_marble_rec *rec)
{
    if (rec->status == 0)
        return;

    if (rec->unk_6c > 0) {
        rec->unk_6c = (int16_t)(rec->unk_6c - 1);
        if (rec->unk_6c == 0 && (rec->mode == 0x21u || rec->mode == 0x22u))
            sis_retarget(rec);
    }

    if (rec->mode == 0x24u) {
        if (rec->drag != 0u)
            rec->drag--;
        if (rec->drag == 0u)
            sis_retarget(rec);
    } else if (rec->status == 2u) {
        sis_anim_step((struct sis_player_rec *)(void *)rec);
        sis_screen_track((struct sis_player_rec *)(void *)rec,
                         (int32_t)SIS_OFF(rec));
        sis_gate((struct sis_player_rec *)(void *)rec);
        return;
    }

    sis_mark_footing((struct sis_player_rec *)(void *)rec);
    sis_roll_steer(rec);
    sis_roll_frame((struct sis_player_rec *)(void *)rec);
}

/* $158CC, tagged for tools/audit.py (FUN_000158cc).
 *
 * THE MARBLE WALK, and it is fourteen instructions: hand each of the
 * two records at sis_marbrec to the dispatcher above. $158D0 holds the
 * base as a literal, $158DA the $7C stride and $158EA the count of two,
 * so it takes NO ARGUMENTS and the array it walks is the typed one
 * recmap.h declares. Nothing else in the routine.
 *
 * A DO-WHILE, BECAUSE THE ROM'S IS ONE. $158EA tests the counter after
 * the call and $158EE branches back, so the first record is dispatched
 * before anything is compared. The count is fixed and both forms visit
 * the same two records, so this is the loop's SHAPE rather than its
 * reach: a `for` emits the test first and costs the entry compare. */
void sis_marble_walk(void)
{
    uint8_t i = 0;

    do {
        sis_marble_dispatch(&sis_marbrec[i]);
        i++;
    } while (i != SIS_MARBREC_COUNT);
}
