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
#include "membus.h"  /* rd_be32 and wr_be32, for the record's two head longs */
#include "recmap.h"
#include "rng.h"     /* sis_rand, which mode 0's head draws from four times */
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
        t->vel_y.all = 0;
        t->vel_x.all = 0;
        sis_t789_anim(t);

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

/* THE THREE SEQUENCES $194BA PLANTS, one per kind, as literal longs at
 * $19516, $19528 and $19532. They are not the two above: a kind 7 gets
 * $21F8A here and $21F7A from the squash, which overwrites it. */
#define SIS_T789_ANIM7 0x21F8Au
#define SIS_T789_ANIM8 0x21A62u
#define SIS_T789_ANIM9 0x21EFEu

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
 * sis_t789_squash above read the way it does: the squash sets the mode
 * to 2, calls here, and this plants the by-kind sequence; then the
 * squash puts its own frame over the top for kinds 9 and 7 and leaves a
 * kind 8 with the $21A62 this chose. */
void sis_t789_anim(struct sis_t789_rec *rec)
{
    uint8_t mode = rec->mode;

    if (mode == 0) {
        sis_t789_mode0(rec);
        sis_t789_face(rec);
        return;
    }
    if (mode == 1) {
        sis_rom_1973c(rec);
        sis_t789_face(rec);
        return;
    }
    if (mode != 2)
        return;

    if (rec->kind == 7) {
        rec->anim = SIS_T789_ANIM7;
    } else if (rec->kind == 8) {
        rec->anim = SIS_T789_ANIM8;
    } else {
        rec->anim = SIS_T789_ANIM9;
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
void sis_t789_mode0(struct sis_t789_rec *rec)
{
    if (rec->kind == 7) {
        uint8_t step = (uint8_t)((uint8_t)sis_rand(5) + rec->res_26[0]);

        rec->res_26[0] = (uint8_t)((uint8_t)(step - 2u) & 0x0Fu);
    } else {
        if (rec->vel_x.all == 0) {
            rec->res_26[0] = (uint8_t)((uint8_t)sis_rand(2) << 3);
        } else {
            rec->res_26[0] =
                (uint8_t)((unsigned)((uint8_t)sis_rand(2) << 3) + 4u);
        }

        if (sis_rand(4) == 0 && rec->kind == 9) {
            rec->res_26[0] = 0x10;
            rec->vel_y.all = 0;
            rec->vel_x.all = 0;
        }
    }

    sis_t789_steer(rec);
}

/* THE FACING FRAMES, one set per kind. A kind 7 has a single sequence
 * and the other two have five each: the four directions and a standing
 * frame for a creature whose whole velocity words are both zero. */
#define SIS_T789_FACE7 0x21F72u

#define SIS_T789_FACE8_DOWN 0x219B2u
#define SIS_T789_FACE8_UP 0x21A32u
#define SIS_T789_FACE8_RIGHT 0x2197Au
#define SIS_T789_FACE8_LEFT 0x219EAu
#define SIS_T789_FACE8_STILL 0x2194Eu

#define SIS_T789_FACE9_DOWN 0x21E3Eu
#define SIS_T789_FACE9_UP 0x21EB6u
#define SIS_T789_FACE9_RIGHT 0x21D4Eu
#define SIS_T789_FACE9_LEFT 0x21DC6u
#define SIS_T789_FACE9_STILL 0x21F06u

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
void sis_t789_face(struct sis_t789_rec *rec)
{
    int16_t vx = rec->vel_x.w.whole;
    int16_t vy = rec->vel_y.w.whole;
    uint8_t kind = rec->kind;

    if (kind == 7) {
        rec->anim = SIS_T789_FACE7;
    } else if (kind == 8) {
        if (vy > 0) {
            rec->anim = SIS_T789_FACE8_DOWN;
        } else if (vy < 0) {
            rec->anim = SIS_T789_FACE8_UP;
        } else if (vx > 0) {
            rec->anim = SIS_T789_FACE8_RIGHT;
        } else if (vx < 0) {
            rec->anim = SIS_T789_FACE8_LEFT;
        } else {
            rec->anim = SIS_T789_FACE8_STILL;
        }
    } else if (kind == 9) {
        if (vy > 0) {
            rec->anim = SIS_T789_FACE9_DOWN;
        } else if (vy < 0) {
            rec->anim = SIS_T789_FACE9_UP;
        } else if (vx > 0) {
            rec->anim = SIS_T789_FACE9_RIGHT;
        } else if (vx < 0) {
            rec->anim = SIS_T789_FACE9_LEFT;
        } else {
            rec->anim = SIS_T789_FACE9_STILL;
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
 * THE KIND IS RE-READ EVERY TIME ROUND. $196D4 loads it again rather
 * than holding it, and the loop calls two ROM routines that take the
 * record, so caching it in a local would be a different routine if
 * either of them ever wrote +$25. */
void sis_t789_steer(struct sis_t789_rec *rec)
{
    uint32_t px;
    uint32_t py;
    uint8_t turn;

    /* $1969A: a record already stopped stays stopped, and nothing below
     * runs - not even the save, which is why the position is untouched
     * rather than restored. */
    if (rec->res_26[0] == 0x10) {
        return;
    }

    px = rec->pos_x.all;
    py = rec->pos_y.all;
    turn = rec->kind == 7 ? 1u : 4u;

    sis_rom_19976(rec);
    if (sis_rom_1937c(rec) != 0) {
        /* $196D2 clears the counter inside this arm, below the first
         * verdict, and so does this. */
        uint8_t n = 0;

        for (;;) {
            if (rec->kind == 7 || (n & 3u) == 0u) {
                rec->pos_x.all = px;
                rec->pos_y.all = py;
                rec->res_26[0] =
                    (uint8_t)((uint8_t)(rec->res_26[0] + turn) & 0x0Fu);
                sis_rom_19976(rec);
                if (sis_rom_1937c(rec) == 0) {
                    break;
                }
            }

            n = (uint8_t)(n + 1u);
            if (n == 12u) {
                /* $19720: every heading is blocked, so the creature
                 * stops where it was. The marker is the same $10 the
                 * entry above tests for. */
                rec->res_26[0] = 0x10;
                rec->vel_y.all = 0;
                rec->vel_x.all = 0;
                break;
            }
        }
    }

    rec->pos_x.all = px;
    rec->pos_y.all = py;
}
