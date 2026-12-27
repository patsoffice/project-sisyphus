/* The mini enemies: the small ones the marble smashes flat.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See mini.h for the argument, and docs/record-format.md for what the
 * nine records are and where their kinds come from.
 */

#include <stdint.h>

#include "mini.h"

#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "rng.h"     /* sis_rand, which mode 0's head draws from four times */
#include "romcall.h"
#include "romdata.h" /* sis_maze, the arena $19460 reads */
#include "score.h"
#include "sndcue.h"

/* THE TWO SPLAT FRAMES, which are ROM addresses and not table entries.
 * $19302 and $19322 store them as literal longs, one per kind, so there
 * is no table to transcribe and no index to get wrong: a type 8 keeps
 * whatever frame it was animating. */
#define SIS_SQUASH_ANIM9 0x21EFEu
#define SIS_SQUASH_ANIM7 0x21F7Au

/* THE SPAWN BOX, two literal longs rather than a table. $1905C and
 * $19076 add $2CA and $2D2 to a scaled draw, so the nine minis land
 * inside a 124-unit square whose corners are those two. */
#define SIS_MINI_SPAWN_X 0x2CAu
#define SIS_MINI_SPAWN_Y 0x2D2u

/* THE SPAWN HEIGHT, the one $19094 writes as a whole long: $3F6E in the
 * integer half and nothing in the fraction. */
#define SIS_MINI_SPAWN_GROUND 0x3F6E0000u

/* $18FFA, tagged for tools/audit.py (FUN_00018ffa).
 *
 * FILL THE ARENA: place all nine minis, three of each kind, at random
 * points inside the spawn box, each on a square the others left free.
 *
 * ALL NINE OR NONE. $19006 walks the array first and returns the moment
 * it finds a LIVE record, so a call with one mini still out does
 * nothing at all. That is the whole of the reentrancy guard, and it is
 * why $190EE has to clear every record rather than the live ones: a
 * teardown that left a status behind would lock the spawner out.
 *
 * AND LIVE MEANS EXACTLY ONE. $19006 is `cmpi.b #1`, so a status of 2
 * is a free record and the spawner fills it in. The differential's f0
 * staged its blocker at 1, where that reading and "nonzero" agree, and
 * a port testing nonzero passed the row: f2 stages a 2 now.
 *
 * THREE OF EACH, BY INDEX AND NOT BY DRAW. $19024 and $19032 are SIGNED
 * byte compares against 3 and 6, so records 0 to 2 are kind 7, 3 to 5
 * are kind 8 and 6 to 8 are kind 9. Nothing random enters the kind.
 *
 * THE RETRY LOOP DRAWS BOTH AXES AGAIN, not just the blocked one.
 * $19092 branches back to $19050, which is the first `pea`, so a
 * rejected point costs two fresh draws. Keeping one axis would consume
 * the RNG at a different rate and every later draw in the frame would
 * differ.
 *
 * THE DRAW IS A WORD AND THE SHIFT DISCARDS WHAT $13A98 LEFT ABOVE IT.
 * $13A98 answers in D0's low word and leaves the high half alone, and
 * $1905A shifts the whole long; but $19064's `asl.l #16` then moves the
 * low word up and pushes everything else out, so the stale half cannot
 * reach the record. The multiply cannot carry into it either: 31 * 4
 * plus $2CA is $346.
 *
 * ONE PART OF THE ORDER AFTER THE LOOP MATTERS AND THE REST IS KEPT
 * BECAUSE THE ROM STATES IT. $199D6 reads the ground, so $19094 has to
 * stay ahead of $190B6, and breaking that fails the differential. The
 * other two orderings here do not, and both were measured rather than
 * assumed: exchanging $194BA with $199D6 passes, because mode 0's
 * dispatch writes the velocity pair, the facing and the animation but
 * never the position or the ground; and moving the +$1A write below the
 * draw loop passes too, since nothing between the two reads it. The
 * four clears are read by neither call.
 *
 * AND THE INDEX IS NOT WRITTEN HERE. $190BC reads +$19 to hand it to
 * $18E6C but nothing in this routine sets it, so the nine indices are
 * whatever put them there: they are written once, outside the spawn
 * path, and a record that lost its index would be added to the display
 * list under another record's name. */
void sis_mini_spawn(void)
{
    uint8_t i;

    for (i = 0; i != SIS_MINIREC_COUNT; i++) {
        if (sis_minirec[i].status == 1u)
            return;
    }

    for (i = 0; i != SIS_MINIREC_COUNT; i++) {
        struct sis_mini_rec *rec = &sis_minirec[i];

        rec->kind = i < 3u ? 7u : (i < 6u ? 8u : 9u);
        rec->status = 1u;
        rec->mode = 0u;

        do {
            rec->pos_x.all = (uint32_t)(uint16_t)
                (sis_rand(0x20) * 4 + (int16_t)SIS_MINI_SPAWN_X) << 16;
            rec->pos_y.all = (uint32_t)(uint16_t)
                (sis_rand(0x20) * 4 + (int16_t)SIS_MINI_SPAWN_Y) << 16;
        } while (sis_mini_blocked(rec) != 0);

        rec->ground.all = SIS_MINI_SPAWN_GROUND;
        rec->res_08[0] = 0u;
        rec->res_08[1] = 0u;
        rec->res_08[2] = 0u;
        rec->res_08[3] = 0u;
        rec->vel_y.all = 0u;
        rec->vel_x.all = 0u;
        rec->steps = 0u;

        sis_mini_anim(rec);
        sis_mini_project(rec);
        sis_mob_add((int32_t)(int8_t)rec->kind, (int32_t)(int8_t)rec->index);
    }
}

/* THE HEIGHT A PLAYER HAS TO BE AT for the minis to notice it, which is
 * the same long $18FFA spawns them on: they share a floor. $19154
 * compares only the integer half. */
#define SIS_MINI_FLOOR 0x3F6Eu

/* $1912C, tagged for tools/audit.py (FUN_0001912c).
 *
 * THE MINI TICKER: step every live mini once, on the fifth level only.
 *
 * LEVEL 4 AND NOTHING ELSE. $19132 is a WORD compare against the level
 * cell, which is zero based, so this whole routine is dead on every
 * other level. That is why ab_cycles cannot reach it and the planted
 * gate has to arm the cell.
 *
 * THE CHASE FLAG IS ONE BIT FOR ALL NINE, and it is computed before any
 * of them move. A player counts if it is alive, standing at the minis'
 * own floor, and in region 1: all three, and $19162 then sets the flag
 * without ever clearing it, so one qualifying player is enough and the
 * slot it is in does not matter.
 *
 * THE SLOT COUNTER IS A BYTE AGAINST A WORD CELL. $19170 sign-extends it
 * and $19174 compares it to sis_nslots with `bne`, so a count this walk
 * steps past would run the loop 32,768 times rather than stopping. Two
 * slots is what the cell holds and the ROM's shape is kept.
 *
 * LIVE HERE MEANS NONZERO, not 1. $19184 is `tst.b`, unlike $19006's
 * `cmpi.b #1` in the spawner beside it, so a mini in any state but dead
 * keeps ticking: a squashed one at status 2 goes on animating.
 *
 * THE MODE IS OVERWRITTEN FROM THE FLAG EVERY TICK, EXCEPT MODE 2.
 * $19190 tests for 2 and skips the write, so mode 2 is sticky and modes
 * 0 and 1 are not states at all: they are the chase flag, recomputed.
 * A mini cannot stay in mode 1 after the player leaves the floor.
 *
 * THE THRESHOLD IS A SIGNED BYTE COMPARE and the counter is cleared only
 * when it fires. $191AA is `cmp.b` with `bgt`, so the work happens when
 * the counter has REACHED the threshold, 1 in mode 1 and 3 otherwise.
 *
 * KIND 7 MOVES ON THE CLOCK AND THE OTHERS MOVE ON THE ANIMATION. That
 * is the whole of the split at $191B6:
 *
 * - a kind 7 in mode 2 advances its animation and calls $194BA only at
 *   the terminator, moving nothing;
 * - a kind 7 in any other mode adds its velocity to its position every
 *   time the threshold fires, and advances the animation only every
 *   fourth such step;
 * - a kind 8 or 9 advances the animation first and moves ONLY at the
 *   terminator, so its position and its walk cycle cannot drift apart.
 *
 * THE TERMINATOR IS A LONG READ THROUGH THE POINTER. $191D0 and $19214
 * compare `(A0)` against -1 after stepping the pointer by four, so the
 * animation list is a run of longs ending in $FFFFFFFF and the record
 * holds a cursor into it rather than an index. The comparison is for
 * equality, so reading it unsigned against $FFFFFFFF is the same test
 * and does not need a signed accessor the membus has no reason to have.
 *
 * AND THE PROJECTION RUNS FOR EVERY LIVE RECORD, whatever any of the
 * above did: $19230 is the join point of all five arms. */
void sis_mini_tick(void)
{
    uint8_t chase = 0u;
    int8_t s;
    uint8_t i;

    if (sis_level != 4u)
        return;

    for (s = 0; (int16_t)s != (int16_t)sis_nslots; s++) {
        const struct sis_player_rec *p = &sis_slots[(uint8_t)s];

        if (p->status == 1u
            && (uint16_t)p->ground.w.whole == SIS_MINI_FLOOR
            && p->region == 1u)
            chase = 1u;
    }

    for (i = 0; i != SIS_MINIREC_COUNT; i++) {
        struct sis_mini_rec *rec = &sis_minirec[i];
        int8_t threshold;

        if (rec->status == 0u)
            continue;

        rec->tick++;
        if (rec->mode != 2u)
            rec->mode = chase;

        threshold = rec->mode == 1u ? 1 : 3;
        if (threshold <= (int8_t)rec->tick) {
            rec->tick = 0u;

            if (rec->kind == 7u) {
                if (rec->mode == 2u) {
                    rec->anim += 4u;
                    if (at_u32(rec->anim) == 0xFFFFFFFFu)
                        sis_mini_anim(rec);
                } else {
                    rec->pos_x.all += rec->vel_x.all;
                    rec->pos_y.all += rec->vel_y.all;
                    rec->steps++;
                    if ((int8_t)rec->steps >= 4) {
                        sis_mini_anim(rec);
                        rec->steps = 0u;
                    }
                }
            } else {
                rec->anim += 4u;
                if (at_u32(rec->anim) == 0xFFFFFFFFu) {
                    rec->pos_x.all += rec->vel_x.all;
                    rec->pos_y.all += rec->vel_y.all;
                    sis_mini_anim(rec);
                }
            }
        }

        sis_mini_project(rec);
    }
}

/* $199D6, tagged for tools/audit.py (FUN_000199d6).
 *
 * PROJECT A MINI ONTO THE SCREEN: publish its two world axes and store
 * the resulting column and row in the record.
 *
 * THE SAME FOUR LINES AS $19EA2 AND THE HEAD OF $1B9CC. Atari wrote the
 * projection out three times and the ROM has three copies of it, one per
 * record family; this is the mini's. The column is a DIFFERENCE of the
 * two axes and the row is a height less HALF THEIR SUM, which is what
 * says which half of the packed long is which.
 *
 * THE HALF IS A LONG `asr`. $19A12 and $19A16 sign-extend both axes
 * before adding, because two words sum to seventeen bits, and $19A1A
 * shifts the long. C's `/ 2` rounds toward zero where `asr` rounds down,
 * so the two disagree on every odd negative sum.
 *
 * PUBLISHING IS NOT INCIDENTAL. $199EE and $199F4 write sis_pub_x and
 * sis_pub_y before reading either back, and those two cells are the
 * argument every heightfield query takes: $1912C calls this at the end
 * of each record it steps, so the pair is left holding the last mini
 * walked. A port that computed the projection from locals would get the
 * same answer here and leave the next query reading stale axes. */
void sis_mini_project(struct sis_mini_rec *rec)
{
    int16_t col;
    int16_t row;

    sis_pub_x = rec->pos_x.w.whole;
    sis_pub_y = rec->pos_y.w.whole;

    col = (int16_t)(sis_pub_y - sis_pub_x + 0x88);
    row = (int16_t)((int16_t)sis_camtotal + rec->ground.w.whole + 0x54);
    row = (int16_t)(row - (int16_t)(((int32_t)sis_pub_x
                                     + (int32_t)sis_pub_y) >> 1));

    /* ONE LONG, AS $19A36 WRITES IT: the column assembled into the high
     * half and the row into the low. */
    rec->screen.all = ((uint32_t)(uint16_t)col << 16)
                      | (uint32_t)(uint16_t)row;
}

/* $190EE, tagged for tools/audit.py (FUN_000190ee).
 *
 * CLEAR EVERY MINI: mark all nine records dead and take each one's
 * motion object off the display list.
 *
 * THE STATUS GOES FIRST AND IT DOES NOT MATTER. $190F8 clears +$18
 * before the call and $18F46 reads the display list rather than the
 * record, so the two are independent; the order here is the ROM's
 * because there is no reason for it to be anything else.
 *
 * THE KIND IS THE TYPE ARGUMENT. $18F46 takes (type, index) and this
 * passes (+$25, +$19), both sign-extended from signed bytes. A mini's
 * kind is 7, 8 or 9 and its index is its place in this array, so the
 * pair names one motion object.
 *
 * READING THAT ORDER TOOK STAGING THE OBJECT OUTRIGHT. $18F46 matches on
 * both bytes, so exchanging them only shows when the two DIFFER, and
 * diff_190ee.rhai's first two vectors peeked the live object's pair
 * instead of writing one: in that window it held the same value twice
 * and the swap passed both. Its n2 now stages kind 7 against index 3.
 *
 * NINE, AND THE LOOP COUNTS TO NINE RATHER THAN TESTING ANYTHING. The
 * walk clears dead records too, which is free and is what makes this a
 * teardown rather than a sweep. */
void sis_mini_clear(void)
{
    uint8_t i;

    for (i = 0; i != SIS_MINIREC_COUNT; i++) {
        sis_minirec[i].status = 0u;
        sis_mob_remove((int32_t)(int8_t)sis_minirec[i].kind,
                       (int32_t)(int8_t)sis_minirec[i].index);
    }
}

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
void sis_mini_squash(struct sis_player_rec *rec)
{
    uint8_t i;

    if (sis_level != 4)
        return;
    if (rec->region != 1)
        return;

    for (i = 0; i != SIS_MINIREC_COUNT; i++) {
        struct sis_mini_rec *t = &sis_minirec[i];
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
        t->vel_y.all = 0;
        t->vel_x.all = 0;
        sis_mini_anim(t);

        if (t->kind == 9) {
            t->anim = SIS_SQUASH_ANIM9;
            sis_sound_request(0x5C);
        } else if (t->kind == 7) {
            t->anim = SIS_SQUASH_ANIM7;
            sis_sound_request(0x5B);
        } else {
            sis_sound_request(0x5A);
        }

        rec->timer.secs = (int16_t)(rec->timer.secs + 3);
        sis_award(rec, 0x0E);
        sis_score_add(rec, 500);
    }
}

/* THE THREE SEQUENCES $194BA PLANTS, one per kind, as literal longs at
 * $19516, $19528 and $19532. They are not the two above: a kind 7 gets
 * $21F8A here and $21F7A from the squash, which overwrites it. */
#define SIS_MINI_ANIM7 0x21F8Au
#define SIS_MINI_ANIM8 0x21A62u
#define SIS_MINI_ANIM9 0x21EFEu

/* $194BA, tagged for tools/audit.py (FUN_000194ba).
 *
 * THE MODE DISPATCH. One record, and what it does with it depends on
 * +$1A: mode 0 and mode 1 each run a pair of routines, mode 2 plants a
 * sequence by kind, and everything else returns having done nothing.
 * Five call sites, four of them in the two tickers $18FFA and $1912C
 * and the fifth the squash in this file.
 *
 * THE MODE IS READ SIGNED AND COMPARED AS AN ADDRESS. $194C0 takes the
 * byte, $194C4 and $194C6 widen it to a long, and $194C8 moves it into
 * A0 so that $194CA can `cmpa.w #0` it. The cast below is that widening.
 *
 * IT CANNOT CHANGE THE ANSWER, AND A TEST FOR IT WOULD BE A FRAUD. The
 * early return at $194CE catches $80 through $FF, but the compares that
 * follow are against 0, 1 and 2 with NO DEFAULT ARM, so an unsigned
 * read sends those same bytes past all three to the same return. The
 * two readings agree on every one of the 256 values, so the port reads
 * a plain byte and spends no instruction on a distinction that has no
 * consequence. What a host group can pin here is the ABSENCE of that
 * default arm, which is group S4's subject, and not the sign. The first
 * draft of this comment claimed teeth the group did not have, and
 * running the break is what said so.
 *
 * THE TWO PAIRS ARE ORDERED. $194E8 runs $1960E before $194F0 runs
 * $1953E, and $194FC runs $1973C before the same $1953E, so $1953E is
 * the shared tail of both live modes and neither mode reaches the
 * other's head.
 *
 * MODE 2 IS THE SQUASHED ONE, which is what makes the overwrite in
 * sis_mini_squash above read the way it does: the squash sets the mode
 * to 2, calls here, and this plants the by-kind sequence; then the
 * squash puts its own frame over the top for kinds 9 and 7 and leaves a
 * kind 8 with the $21A62 this chose. */
void sis_mini_anim(struct sis_mini_rec *rec)
{
    uint8_t mode = rec->mode;

    if (mode == 0) {
        sis_mini_mode0(rec);
        sis_mini_face(rec);
        return;
    }
    if (mode == 1) {
        sis_mini_chase(rec);
        sis_mini_face(rec);
        return;
    }
    if (mode != 2)
        return;

    if (rec->kind == 7) {
        rec->anim = SIS_MINI_ANIM7;
    } else if (rec->kind == 8) {
        rec->anim = SIS_MINI_ANIM8;
    } else {
        rec->anim = SIS_MINI_ANIM9;
    }
}

/* $1960E, tagged for tools/audit.py (FUN_0001960e).
 *
 * MODE 0'S HEAD, and it is here rather than left to the ROM because
 * LEAVING IT THERE MADE THE DISPATCH ABOVE WRONG. The oracle's row for
 * $194BA failed on probe 35 with 13 bytes differing, every one of them a
 * store behind $1966A's branch, and the cause was a register: see the
 * note on $19664 below.
 *
 * WHAT IT PICKS is the byte at +$26, which $19692 reads back and which
 * it refuses to act on when the value is $10. A kind 7 steps the byte it
 * already holds by the draw minus two and keeps four bits, so it walks a
 * sixteen-value field and wraps; every other kind is given 0 or 8 when
 * the record's +$00 long is clear and 4 or 12 when it is not. The values
 * and the wrap read like a heading, four-point for most kinds and
 * sixteen-point for a 7, with $10 as the off-value - but the readers
 * that would settle that are in $19692, so the field keeps its res_ name
 * until that routine is written.
 *
 * $19664 AND THE REGISTER THAT CROSSES THE CALL. The fourth draw is
 * tested with `tst.l D0` at $19666, and $13A98 writes only the LOW WORD
 * of D0: the high half at that point is whatever reached the routine.
 * Three facts make the test exactly "the answer is zero", and the port
 * depends on all three:
 *
 *   - $1960E HAS ONE CALLER. $194E8, the mode 0 arm of $194BA, which
 *     leaves D0 holding the sign-extended mode, and on that arm the mode
 *     is 0.
 *   - NOTHING BETWEEN THE ENTRY AND $19664 TOUCHES THE HIGH HALF.
 *     $19616 is a `movea`, and the two draws that can precede it feed
 *     `asl.l #3` a value of at most 1, which reaches 8.
 *   - THE KIND 7 ARM NEVER GETS THERE, so its own draw cannot carry
 *     anything into the high half either.
 *
 * WHICH IS WHY THE TWO ROUTINES LAND TOGETHER. With Atari's $1960E and
 * our $194BA, the first fact fails: our C leaves whatever it likes in
 * D0, the `tst.l` is then non-zero whatever the draw said, and a kind 9
 * record never stops. src/rom3asm.S carries the other half of the same
 * hazard, for callers of $13A98 that this file does not own. */
void sis_mini_mode0(struct sis_mini_rec *rec)
{
    if (rec->kind == 7) {
        uint8_t step = (uint8_t)((uint8_t)sis_rand(5) + rec->facing);

        rec->facing = (uint8_t)((uint8_t)(step - 2u) & 0x0Fu);
    } else {
        if (rec->vel_x.all == 0) {
            rec->facing = (uint8_t)((uint8_t)sis_rand(2) << 3);
        } else {
            rec->facing =
                (uint8_t)((unsigned)((uint8_t)sis_rand(2) << 3) + 4u);
        }

        if (sis_rand(4) == 0 && rec->kind == 9) {
            rec->facing = 0x10;
            rec->vel_y.all = 0;
            rec->vel_x.all = 0;
        }
    }

    sis_mini_steer(rec);
}

/* THE FACING FRAMES, one set per kind. A kind 7 has a single sequence
 * and the other two have five each: the four directions and a standing
 * frame for a creature whose whole velocity words are both zero. */
#define SIS_MINI_FACE7 0x21F72u

#define SIS_MINI_FACE8_DOWN 0x219B2u
#define SIS_MINI_FACE8_UP 0x21A32u
#define SIS_MINI_FACE8_RIGHT 0x2197Au
#define SIS_MINI_FACE8_LEFT 0x219EAu
#define SIS_MINI_FACE8_STILL 0x2194Eu

#define SIS_MINI_FACE9_DOWN 0x21E3Eu
#define SIS_MINI_FACE9_UP 0x21EB6u
#define SIS_MINI_FACE9_RIGHT 0x21D4Eu
#define SIS_MINI_FACE9_LEFT 0x21DC6u
#define SIS_MINI_FACE9_STILL 0x21F06u

/* $1953E, tagged for tools/audit.py (FUN_0001953e).
 *
 * POINT THE CREATURE THE WAY IT IS MOVING. Both arms of the dispatch
 * above run this last, so whatever the head did to the velocity, this is
 * what turns it into a sequence. Two call sites, $194F0 and $194FC,
 * which are those two arms.
 *
 * THE Y AXIS WINS. $19582 tests the y velocity first and only reaches
 * the x tests when it is exactly zero, so a creature moving diagonally
 * faces up or down and never left or right. Writing the pair the other
 * way round would agree on every straight move and differ on every
 * diagonal one, which is most of them.
 *
 * ONLY THE WHOLE WORDS ARE READ. `move.w (A1),D2w` takes the first word
 * of each long, so a creature with a velocity below one pixel a frame
 * faces the standing frame while it moves: see the note on the velocity
 * pair in src/mobrec.h.
 *
 * THE KIND IS SIGN-EXTENDED AND IT CANNOT MATTER, for the reason
 * $194BA's own note gives at length: there is no default arm, so a byte
 * of $87 exits whether it reads as -121 or as 135. A group claiming to
 * catch the sign here would pass with the cast removed. */
void sis_mini_face(struct sis_mini_rec *rec)
{
    int16_t vx = rec->vel_x.w.whole;
    int16_t vy = rec->vel_y.w.whole;
    uint8_t kind = rec->kind;

    if (kind == 7) {
        rec->anim = SIS_MINI_FACE7;
    } else if (kind == 8) {
        if (vy > 0) {
            rec->anim = SIS_MINI_FACE8_DOWN;
        } else if (vy < 0) {
            rec->anim = SIS_MINI_FACE8_UP;
        } else if (vx > 0) {
            rec->anim = SIS_MINI_FACE8_RIGHT;
        } else if (vx < 0) {
            rec->anim = SIS_MINI_FACE8_LEFT;
        } else {
            rec->anim = SIS_MINI_FACE8_STILL;
        }
    } else if (kind == 9) {
        if (vy > 0) {
            rec->anim = SIS_MINI_FACE9_DOWN;
        } else if (vy < 0) {
            rec->anim = SIS_MINI_FACE9_UP;
        } else if (vx > 0) {
            rec->anim = SIS_MINI_FACE9_RIGHT;
        } else if (vx < 0) {
            rec->anim = SIS_MINI_FACE9_LEFT;
        } else {
            rec->anim = SIS_MINI_FACE9_STILL;
        }
    }
}

/* $19692, tagged for tools/audit.py (FUN_00019692).
 *
 * TRY A HEADING, AND TURN UNTIL ONE IS CLEAR. $19976 advances the record
 * along its current heading and $1937C says whether it may stand where
 * that put it; this is the loop around the pair, and the record's own
 * position is restored on every exit. The one caller is mode 0's head,
 * which runs this as its tail.
 *
 * THE MOVE IS PROVISIONAL AND ALWAYS UNDONE. $196A4 saves both position
 * longs and both exits write them back, so the only state this leaves is
 * the heading at +$26 and the velocity pair $19976 wrote from it. The
 * actual move happens elsewhere, from that velocity.
 *
 * A NONZERO ANSWER MEANS BLOCKED, which the branch sense is easy to read
 * backwards: $196CE is `beq` to the exit, so a ZERO answer ends the
 * search. $1937C returns 1 when $193D8 or the terrain bitmap objects, so
 * zero is the clear case and the search stops on finding one.
 *
 * TWELVE ATTEMPTS, OF WHICH A KIND 8 OR 9 USES THREE. $196DE masks the
 * counter with 3 and skips the body unless it is zero, so those kinds
 * turn by 4 on attempts 0, 4 and 8 - three of the four headings - while
 * a kind 7 turns by 1 on every attempt and sees all twelve. The counter
 * is a byte and reaches 11, so its sign extension at $196E0 cannot be
 * seen and a group claiming to catch it would be a fraud.
 *
 * AND NEITHER CAN THE MASK ITSELF, which is worth writing down because
 * it looks like the most testable line here. Opening the gate so a kind
 * 8 retried on every attempt changes NO ANSWER: the heading advances by
 * 4 and wraps at 16, so the four headings repeat on a cycle of four and
 * twelve attempts reach exactly the three the gate allows, the fourth
 * being the entry heading that was already found blocked. Every host
 * group and every board vector passes with the mask removed, and it was
 * removed to check. What the mask decides is how many times the same
 * three are tried, which is cost: check-cycles-planted is where it
 * shows, not an assert.
 *
 * THE KIND IS RE-READ EVERY TIME ROUND. $196D4 loads it again rather
 * than holding it, and the loop calls two ROM routines that take the
 * record, so caching it in a local would be a different routine if
 * either of them ever wrote +$25. */
void sis_mini_steer(struct sis_mini_rec *rec)
{
    uint32_t px;
    uint32_t py;
    uint8_t turn;

    /* $1969A: a record already stopped stays stopped, and nothing below
     * runs - not even the save, which is why the position is untouched
     * rather than restored. */
    if (rec->facing == 0x10) {
        return;
    }

    px = rec->pos_x.all;
    py = rec->pos_y.all;
    turn = rec->kind == 7 ? 1u : 4u;

    sis_mini_step(rec);
    if (sis_mini_blocked(rec) != 0) {
        /* $196D2 clears the counter inside this arm, below the first
         * verdict, and so does this. */
        uint8_t n = 0;

        for (;;) {
            if (rec->kind == 7 || (n & 3u) == 0u) {
                rec->pos_x.all = px;
                rec->pos_y.all = py;
                rec->facing =
                    (uint8_t)((uint8_t)(rec->facing + turn) & 0x0Fu);
                sis_mini_step(rec);
                if (sis_mini_blocked(rec) == 0) {
                    break;
                }
            }

            n = (uint8_t)(n + 1u);
            if (n == 12u) {
                /* $19720: every heading is blocked, so the creature
                 * stops where it was. The marker is the same $10 the
                 * entry above tests for. */
                rec->facing = 0x10;
                rec->vel_y.all = 0;
                rec->vel_x.all = 0;
                break;
            }
        }
    }

    rec->pos_x.all = px;
    rec->pos_y.all = py;
}

/* $198BC, tagged for tools/audit.py (FUN_000198bc).
 *
 * TURN WITHOUT MOVING. $19692 above and this one are the same search
 * written twice, and the difference is in the name: $19692 leaves the
 * creature pointing somewhere it can go and this one only CHOOSES the
 * heading, restoring the position on every exit. Its one caller is the
 * chase at $1973C, which has just written a heading at the player and
 * wants the nearest one to it that is not into a wall.
 *
 * THREE THINGS SEPARATE IT FROM $19692, and all three are in the five
 * instructions at $198FC to $19936:
 *
 *   - $19900 is `subq.b #4,(0x26,A2)`, a BYTE subtract in the record
 *     with no mask, so a facing of 0 becomes $FC. Nothing reads it in
 *     that state: the first thing the loop does is add the turn and
 *     mask, and $FC + 4 masked is 0 again, which is the point.
 *   - $19932 compares the turned facing against the ENTRY one, saved in
 *     D4 before the subtract, and skips the probe when they match. That
 *     is what the back-up by four is for: without it a kind 8 would
 *     spend its first attempt re-testing the heading the caller just
 *     found blocked.
 *   - the budget is NINE at $19954, not twelve.
 *
 * THAT MIDDLE ONE IS NOT OBSERVABLE IN STATE, and it is only honest to
 * say so where the claim would otherwise be read off the comment. The
 * heading it skips has just been found blocked at the same position, so
 * probing it again returns the same answer and the attempt that follows
 * overwrites what the probe wrote. Removing the test leaves all 75
 * board vectors and the whole host file passing. What it costs is two
 * calls, which a cycle count would show and no gate can fail on. The
 * other two differences fail the board vectors when removed, and so do
 * the restore inside the loop, the clear on the exhausted path and the
 * turn being 1 for a kind 7.
 *
 * WHICH LEAVES A KIND 8 WITH TWO PROBES, not three. Its attempts land
 * on counter values 0, 4 and 8, the first of those is the skipped one,
 * and the counter stops at 9: so it tries the heading four round and
 * the one eight round, and never twelve. A kind 7 turns on every
 * attempt and gets eight probes, three below the entry heading and five
 * above, with the entry itself skipped in the middle.
 *
 * THE VELOCITY IS THE ONE THING IT DOES LEAVE BEHIND, from whichever
 * probe's step ran last, which is $19976's doing rather than this
 * routine's. On the exhausted path $19960 clears the pair. */
void sis_mini_turn(struct sis_mini_rec *rec)
{
    uint32_t px;
    uint32_t py;
    uint8_t turn;

    /* $198C4: the same stopped marker $19692 tests. */
    if (rec->facing == 0x10u) {
        return;
    }

    px = rec->pos_x.all;
    py = rec->pos_y.all;
    turn = rec->kind == 7 ? 1u : 4u;

    sis_mini_step(rec);
    if (sis_mini_blocked(rec) != 0) {
        /* $198FC saves the entry heading in D4 before $19900 backs it
         * up, which is the only reason the two can be compared later. */
        uint8_t was = rec->facing;
        uint8_t n = 0;

        rec->facing = (uint8_t)(rec->facing - 4u);

        for (;;) {
            if (rec->kind == 7 || (n & 3u) == 0u) {
                rec->pos_x.all = px;
                rec->pos_y.all = py;
                rec->facing =
                    (uint8_t)((uint8_t)(rec->facing + turn) & 0x0Fu);

                /* $19932: the heading the caller came in with has
                 * already been found blocked, so it is not retried. */
                if (rec->facing != was) {
                    sis_mini_step(rec);
                    if (sis_mini_blocked(rec) == 0) {
                        break;
                    }
                }
            }

            n = (uint8_t)(n + 1u);
            if (n == 9u) {
                rec->facing = 0x10u;
                rec->vel_y.all = 0;
                rec->vel_x.all = 0;
                break;
            }
        }
    }

    rec->pos_x.all = px;
    rec->pos_y.all = py;
}

/* A WORD ABSOLUTE VALUE, spelled the way the ROM spells it. $1976E
 * zero-extends the word into a long, negates the LONG, and keeps the low
 * word, which is a 16-bit negation and wraps for $8000 exactly as this
 * does. `(uint16_t)-v` on the promoted int would be the same value; the
 * cast pair is here to say that the wrap is Atari's and not an accident.
 *
 * $193D8 BELOW SPELLS ITS TWO THE SAME WAY, at $19414 and $1942E, so one
 * helper covers three sites in two routines.
 */
static uint16_t sis_absw(int16_t v)
{
    return v < 0 ? (uint16_t)(0u - (unsigned)(uint16_t)v) : (uint16_t)v;
}

/* $19460, tagged for tools/audit.py (FUN_00019460).
 *
 * IS THIS POSITION INSIDE A WALL? The arena is 16 rows of 16 bits in
 * sis_maze, transcribed from $24496; a set bit is wall. Both coordinates
 * are shifted right by 3 and biased to index it, and anything off the
 * grid is wall too, which is what keeps a creature inside.
 *
 * NOTHING RANGE-CHECKS THE POSITION BEFORE THE BIAS, so each axis wraps
 * in eight bits and a position 256 cells away comes back INSIDE the
 * grid. $1946E and $19476 are `subi.b`, which is where the wrap lives;
 * group X5 in tests/test_mini.c is what holds it, against the plausible
 * fix of rejecting a far position outright.
 *
 * THE WIDTH OF THAT SUBTRACT IS NOT OBSERVABLE, and a comment here used
 * to claim it was. Narrowing commutes with subtraction, so taking the
 * low byte and then subtracting gives what subtracting and then taking
 * the low byte gives, for every input. A teeth test on the difference
 * passed, which is the only reason this is written down rather than
 * asserted: there is no edit for a group to catch.
 *
 * THE COLUMN COMES FROM X AND THE ROW FROM Y, which is only visible in
 * the order the two are consumed: $1949A doubles the ROW to index the
 * table and $194AA shifts by the COLUMN to pick the bit.
 *
 * ATARI SIGN-EXTENDS THE ROW WORD AND IT CHANGES NOTHING. $194A6 is
 * `ext.l` on the table entry, so a row with bit 15 set is $FFFF8000
 * before the mask; every extended bit is above bit 15 and the mask never
 * reaches them, so the answer is the same and this does not model it. */
int32_t sis_mini_wall(int16_t x, int16_t y)
{
    int8_t col = (int8_t)(uint8_t)((uint8_t)(int16_t)(x >> 3) - 0x59u);
    int8_t row = (int8_t)(uint8_t)((uint8_t)(int16_t)(y >> 3) - 0x5Au);

    if (col < 0 || col > 15 || row < 0 || row > 15) {
        return 1;
    }

    return (sis_maze[row] & (uint16_t)(1u << (unsigned)col)) != 0u ? 1 : 0;
}

/* $193D8, tagged for tools/audit.py (FUN_000193d8).
 *
 * IS ANOTHER CREATURE STANDING HERE? It walks all nine mini records and
 * answers 1 at the first live one, other than the record passed, whose
 * position is inside a box 12 each way of the coordinates asked about.
 *
 * THE RECORD PASSED IS COMPARED BY ADDRESS, not by index: $193F0 is
 * `cmp.l A1,D3`. So this skips the caller's own record wherever it sits
 * in the array, and a caller that passed a copy would get an answer
 * against itself.
 *
 * A FLATTENED ONE IS NOT AN OBSTACLE. $193FE skips mode 2, which
 * mobrec.h records as the squashed state, so a creature walks over a
 * splat.
 *
 * THE BOX IS COMPARED UNSIGNED. $19440 and $19446 are `bls` against 12,
 * on a 16-bit absolute value, so the test is `< 12` on an unsigned word
 * and a difference of exactly 12 is clear.
 *
 * THE COORDINATES ARE THE CALLER'S, NOT THE RECORD'S. $1937C reads the
 * words at +$0C and +$10 and pushes them, which matters because the
 * search above moves the record provisionally before asking: the
 * position tested is the one it would move TO. */
int32_t sis_mini_near(const struct sis_mini_rec *rec, int16_t x, int16_t y)
{
    const struct sis_mini_rec *p = sis_minirec;
    uint8_t i = 0;

    do {
        if (p != rec && p->status != 0u && p->mode != 2u
            && sis_absw((int16_t)(p->pos_x.w.whole - x)) < 0x0Cu
            && sis_absw((int16_t)(p->pos_y.w.whole - y)) < 0x0Cu) {
            return 1;
        }
        p++;
        i = (uint8_t)(i + 1u);
    } while (i != SIS_MINIREC_COUNT);

    return 0;
}

/* $1937C, tagged for tools/audit.py (FUN_0001937c).
 *
 * MAY THE RECORD STAND WHERE IT IS? The two tests in order, stopping at
 * the first objection: another creature first, then the wall.
 *
 * THE ORDER IS VISIBLE AND WORTH KEEPING. $193AC branches straight out on
 * a crowded answer, so the wall is never consulted for a position already
 * occupied. Swapping them answers the same for every input, which is why
 * no host group can see the order and why this comment carries it. */
int32_t sis_mini_blocked(struct sis_mini_rec *rec)
{
    int16_t x = rec->pos_x.w.whole;
    int16_t y = rec->pos_y.w.whole;

    if (sis_mini_near(rec, x, y) != 0) {
        return 1;
    }

    return sis_mini_wall(x, y) != 0 ? 1 : 0;
}

/* $19976, tagged for tools/audit.py (FUN_00019976).
 *
 * TAKE ONE STEP ALONG THE HEADING. The facing byte picks a word from
 * each of two 16-entry tables, $244B6 across and $244D6 down; each word
 * is sign-extended and shifted left 8 into the 16.16 the positions are
 * kept in.
 *
 * THE POSITION AND THE VELOCITY DISAGREE, and transcribing that is the
 * whole job. $199AE and $199B4 add the FULL step to pos_x and pos_y
 * BEFORE $199B8 looks at the kind; only the copy that lands in vel_x and
 * vel_y is quartered, and only for kind 7. So a kind 7 creature moves at
 * the same rate as the others and REPORTS a quarter of it. Quartering
 * once and using the result for both is the obvious tidy-up and it
 * halves nothing: it changes where the creature is. diff_19976.rhai's
 * S0 and S1 are what hold the two apart.
 *
 * THE FACING IS 0 TO 15 AT EVERY CALL. Both callers, $1969A and $198BC,
 * return on $10 before reaching here and mask with $0F whenever they
 * turn, so the sixteen headings are the whole range. The ROM's index is
 * a sign-extended byte with no mask, which for any other value would
 * read whatever follows the tables: the y table follows the x one, and
 * the bird spawn points follow that. Nothing reaches it, and a mask here
 * would be a guard Atari does not have.
 *
 * THE SHIFTS ARE WHERE THE SIGN SHOWS. Eight of the sixteen headings
 * have a negative component, so reading the table word unsigned sends
 * the creature the wrong way by a long; and the quartering is an
 * arithmetic shift, which matters for exactly the same eight. */
void sis_mini_step(struct sis_mini_rec *rec)
{
    /* The left shift is done unsigned: shifting a negative long is not
     * C, and every one of these words can be negative. */
    int32_t dx = (int32_t)((uint32_t)(int32_t)sis_stepx[rec->facing] << 8);
    int32_t dy = (int32_t)((uint32_t)(int32_t)sis_stepy[rec->facing] << 8);

    rec->pos_x.all = (uint32_t)((int32_t)rec->pos_x.all + dx);
    rec->pos_y.all = (uint32_t)((int32_t)rec->pos_y.all + dy);

    if (rec->kind == 7u) {
        dx >>= 2;
        dy >>= 2;
    }

    rec->vel_x.all = (uint32_t)dx;
    rec->vel_y.all = (uint32_t)dy;
}

/* $1973C, tagged for tools/audit.py (FUN_0001973C).
 *
 * THE CHASE, mode 1's head. It walks the player slots for the nearest
 * live marble and points the creature at it, then hands the record to
 * $198BC, which is the heading search again with a nine-attempt budget.
 *
 * THE DISTANCE IS OCTAGONAL, not Euclidean: $197A2 and $197AE both take
 * the larger of the two axes times 16 and add the smaller times 6, which
 * is the usual cheap stand-in for a hypotenuse and is good to about 4%.
 * Every step of it is WORD WIDE and wraps: a marble 4096 pixels away
 * shifts its distance out of the word, so the arithmetic is written in
 * uint16_t rather than widened to int.
 *
 * SLOT 0 IS THE DEFAULT TARGET. $19748 points the winner at the first
 * slot before the walk and $19744 seeds the best distance at 320, so a
 * creature with no live marble within 320 units chases slot 0 wherever
 * it is, and a creature on a board with no live marble at all chases a
 * dead record. The ROM never asks whether a winner was found.
 *
 * THE TWO KINDS READ THE DIRECTION DIFFERENTLY. A kind 7 gets one of
 * sixteen headings: $19824 reads how far the axes differ in 16-pixel
 * cells for the low two bits and $1984C adds a multiple of 4 for the
 * quadrant. A kind 8 or 9 gets one of four, from the sign of the y
 * distance alone unless it is zero.
 *
 * AND THE SHIFTS DIFFER IN KIND. The sixteen-way arm shifts the
 * ABSOLUTE value with `lsr` and the four-way arm shifts the SIGNED one
 * with `asr`, which is why this reads the sign from the shifted value
 * on one arm and from the raw difference on the other. */
void sis_mini_chase(struct sis_mini_rec *rec)
{
    struct sis_player_rec *best = &sis_slots[0];
    struct sis_player_rec *p = &sis_slots[0];
    uint16_t near = 0x140;
    uint8_t s = 0;
    int16_t dx;
    int16_t dy;

    /* THE SLOT POINTER WALKS, as $197C2's `add #$E2` does, rather than
     * being indexed from the counter. Written as `&sis_slots[s]` GCC
     * recomputed the stride twice an iteration, in long arithmetic, and
     * lost the pointer between the status test and the second read. */
    while ((uint16_t)(int16_t)(int8_t)s != sis_nslots) {
        /* $19756: a dead slot is no target, and the count includes it. */
        if (p->status != 0) {
            uint16_t ax = (uint16_t)(sis_absw((int16_t)(rec->pos_x.w.whole
                                                        - p->pos_x.w.whole))
                                     << 4);
            uint16_t ay = (uint16_t)(sis_absw((int16_t)(rec->pos_y.w.whole
                                                        - p->pos_y.w.whole))
                                     << 4);
            uint16_t far = ax < ay ? ay : ax;
            uint16_t nearer = ax < ay ? ax : ay;
            uint16_t d = (uint16_t)((uint16_t)((uint16_t)(nearer >> 3) * 3u)
                                    + far);

            if (d < near) {
                near = d;
                best = p;
            }
        }

        p++;
        s = (uint8_t)(s + 1u);
    }

    dx = (int16_t)(rec->pos_x.w.whole - best->pos_x.w.whole);
    dy = (int16_t)(rec->pos_y.w.whole - best->pos_y.w.whole);

    if (rec->kind == 7) {
        uint16_t cx = (uint16_t)(sis_absw(dx) >> 4);
        uint16_t cy = (uint16_t)(sis_absw(dy) >> 4);

        if (cy == 0) {
            rec->facing = 0;
        } else if (cx > cy) {
            rec->facing = 1;
        } else if (cy > cx) {
            rec->facing = 3;
        } else {
            rec->facing = 2;
        }

        /* $1984C: and the quadrant on top, as a second write to the
         * same byte. A zero on either axis takes the fourth arm and
         * adds nothing, which is what puts the straight-line cases in
         * the first quadrant's block. */
        if (dx > 0 && dy < 0) {
            rec->facing = (uint8_t)(rec->facing + 12u);
        } else if (dx < 0 && dy < 0) {
            rec->facing = (uint8_t)(rec->facing + 8u);
        } else if (dx < 0 && dy > 0) {
            rec->facing = (uint8_t)(rec->facing + 4u);
        }
    } else {
        int16_t cx = (int16_t)(dx >> 4);
        int16_t cy = (int16_t)(dy >> 4);

        if (cy > 0) {
            rec->facing = 4;
        } else if (cy < 0) {
            rec->facing = 0x0C;
        } else if (cx > 0) {
            rec->facing = 0;
        } else {
            rec->facing = 8;
        }
    }

    sis_mini_turn(rec);
}
