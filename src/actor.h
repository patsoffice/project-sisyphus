/* The type $04 actors: $14966, the chase, and $1493C, the walk over
 * all four of them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ACTOR_H
#define SISYPHUS_ACTOR_H

/* For $25E7C's mode, which is a long. The header carried no includes
 * while every prototype in it took a record pointer alone. */
#include <stdint.h>

struct sis_actor_rec;
struct sis_player_rec;

/* $14966. One record, no answer: one frame of one actor. It paces the
 * animation sequence, steers toward the record it chases, and publishes
 * the result. actor.c has the detail, and diff_14966.rhai asked the
 * board for the arithmetic. */
void sis_actor_tick(struct sis_actor_rec *rec);

/* $14E92. One long, the marble record, and an answer the caller acts on:
 * 1 for a catch, 5 for a level the scan does not run on, and otherwise
 * the last live record's ground byte. actor.c has the detail. */
int32_t sis_caught(struct sis_player_rec *marble);

/* $14DEC. THE NEAREST STOP ON THE PATH: walk the chain at +$4E, measure
 * each stop against the cell the actor stands in with the octagonal
 * metric, and point +$4A at the closest. First of equals wins.
 *
 * IT LEAVES +$4A ALONE WHEN NOTHING WINS, where the ROM writes an
 * uninitialized D6. See actor.c for why no call can tell the two apart
 * and why the board differential cannot carry a vector for it. */
void sis_actor_nearstop(struct sis_actor_rec *rec);

/* $25E7C. DRAG ON A VELOCITY PAIR, BY SPEED: fold +$00 and +$04 into
 * one octagonal magnitude, read a per-speed amount off the $1EEF8 curve
 * with the low bits interpolated, and rescale both axes by what is left
 * after the mode's share of that amount is taken off.
 *
 * THE MODE IS A LONG whose low byte decides, as the ROM reads it: 2
 * takes the amount four times off both axes, 3 takes it five times off
 * x and once off y, 4 ADDS a quarter of it, and anything else takes it
 * once. The 68010's divu.w, overflow and all, is in actor.c. */
void sis_actor_drag(struct sis_actor_rec *rec, int32_t mode);

/* $15FE6. IS PLAYER B AHEAD OF PLAYER A? The smaller region leads, and
 * within one region the smaller cell sum does. 0 unless both players are
 * live at exactly 1. The answer is about the SECOND argument, which is
 * the ROM's order and not this name's. */
struct sis_player_rec;
int32_t sis_player_ahead(const struct sis_player_rec *a,
                         const struct sis_player_rec *b);

/* $15670. WHICH PLAYER THIS ACTOR CHASES: walk the live player slots
 * keeping the last that passes five tests, drop one another actor has
 * already claimed, record the survivor's index in +$56, and take mode 1
 * if the two are between $180 and $280 apart on the routine's own
 * octagonal metric.
 *
 * ONLY A MODE 0 REACHES IT. $15266 tests the mode again after the
 * walk's arms have run, so a record that arrived as a 3 and was
 * rewritten to 0 gets here and one that stayed a 3 does not. */
void sis_actor_target(struct sis_actor_rec *rec);

/* $14BCE. A FREE ACTOR RECORD, or NULL when all four are live. It
 * answers the LAST free one, and the ROM's -1 is put back by the shim
 * rather than carried through C, which actor.c explains. */
struct sis_actor_rec *sis_actor_free(void);

/* $14C0C. IS THIS SPAWN ENTRY ALREADY OUT? 1 when a live record stands
 * on the entry's path, 0 otherwise. Both tests have to hold on the same
 * record, and the path compared is the base at +$4E rather than the
 * cursor. */
struct sis_actor_spawn;
int32_t sis_actor_held(const struct sis_actor_spawn *entry);

/* $14C46. THE ACTORS THE COURSE SCROLLS IN AND OUT: place one for every
 * spawn-list entry the move from band `from` to band `to` crossed into,
 * then remove every record whose own band the move crossed out of.
 *
 * THE WALK STOPS DEAD when the record table is full, rather than
 * skipping the entry: $14BCE is asked before the entry is tested at all.
 * actor.c has the detail and the per-level entry counts. */
void sis_actor_spawn(int32_t from, int32_t to);

/* $1493C. No arguments, no answer: the tick over all four records, in
 * index order. The ROM's one call site is the per-frame dispatch. */
void sis_actor_tick_all(void);

/* $15148. The state machine the tick above runs from three places:
 * seven modes, each with its own arm, and a mode outside 0 to 6 doing
 * nothing. One record, no answer. */
void sis_actor_state(struct sis_actor_rec *rec);

/* $2255A, carried by tools/romdata.py: a marble muncher's hop height,
 * indexed by its chase phase less six. 32 entries are reachable, the
 * guard at $14A0A admitting a phase over 5 and under $26, and the arc
 * is 30 of them: it rises to $20, comes back down and ends below the
 * ground it left. The last two read zero. */
extern const int8_t sis_acthop[32];

#endif /* SISYPHUS_ACTOR_H */
