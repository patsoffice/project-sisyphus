/* The mini enemies: the small ones the marble smashes flat.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NINE RECORDS AT $401890, which the ROM gives types 7, 8 and 9 and
 * which share one array. They are called mini here rather than enemy
 * because sis_enemy_rec is already taken, by the type $29 aliens that
 * detach from the playfield; these are the other thing entirely.
 */

#ifndef SISYPHUS_MINI_H
#define SISYPHUS_MINI_H

#include <stdint.h>

#include "players.h"

/* $1924E. ONE ARGUMENT, the player record: $19252 reads (0x18,SP), past
 * the 20 bytes `movem.l` saved. Nothing is returned and the record is
 * written, so it cannot be const - the clock at +$6A goes up by three
 * per squash, and the award below writes four more fields.
 *
 * The three thresholds, the two tables and what +$6A buys are in
 * docs/record-format.md under "Types 7, 8 and 9". */
void sis_mini_squash(struct sis_player_rec *rec);

/* $194BA. One mini record, pushed bare at all five call sites. Modes 0
 * and 1 each run a pair of ROM routines, mode 2 plants a sequence by
 * kind, and every other mode returns. mini.c says why a negative mode
 * matters. */
struct sis_mini_rec;
void sis_mini_anim(struct sis_mini_rec *rec);

/* $1960E. The head of the dispatch's mode 0 arm, and its only caller is
 * that arm. It picks the byte at +$26 and runs $19692. mini.c says why
 * it could not stay Atari's once $194BA stopped being so. */
void sis_mini_mode0(struct sis_mini_rec *rec);

/* $1953E. The tail BOTH live arms run, which turns the velocity pair
 * into an animation. Two call sites, one per arm, both ours. */
void sis_mini_face(struct sis_mini_rec *rec);

/* $19692. The heading search mode 0's head runs as its own tail: step,
 * ask whether the step is clear, turn and retry. One call site. */
void sis_mini_steer(struct sis_mini_rec *rec);

/* $1973C. Mode 1's head: the chase, which points the creature at the
 * nearest live marble. One call site, in the dispatch above. */
void sis_mini_chase(struct sis_mini_rec *rec);

/* $1937C. MAY THE RECORD STAND WHERE IT IS? Nonzero if not. It asks the
 * two below in order and stops at the first objection, so a position
 * inside another creature is never also tested against the wall.
 *
 * THE ANSWER IS A WHOLE LONG. $193CC is `move.b D2b,D0b` followed by
 * `ext.w` and `ext.l`, so a caller's `tst.l` reads a value this wrote
 * entire. The same instruction after $13A98 does NOT: see src/rom3asm.S.
 *
 * Two call sites, both in the heading search above. */
int32_t sis_mini_blocked(struct sis_mini_rec *rec);

/* $193D8. IS ANOTHER CREATURE STANDING HERE? Nonzero if one of the other
 * eight records is live, not flattened, and inside a box 12 each way of
 * the position asked about. The record passed is the one to skip, so a
 * creature never blocks itself.
 *
 * One call site, in $1937C above. */
int32_t sis_mini_near(const struct sis_mini_rec *rec, int16_t x, int16_t y);

/* $19460. IS THIS POSITION INSIDE A WALL? Nonzero if so, and nonzero for
 * anything off the 16 by 16 grid, which is what keeps a creature inside
 * the arena. The grid is sis_maze, transcribed from $24496.
 *
 * One call site, in $1937C above. */
int32_t sis_mini_wall(int16_t x, int16_t y);

/* $19976. ONE STEP ALONG THE RECORD'S HEADING. The facing byte indexes
 * sis_stepx and sis_stepy; the full step is added to the position, and a
 * copy of it lands in the velocity pair, quartered for kind 7 only.
 *
 * THE TWO DISAGREE ON PURPOSE: the position always gets the whole step.
 * Four call sites, two in $19692 and two in $198BC. */
void sis_mini_step(struct sis_mini_rec *rec);

/* $198BC. TURN WITHOUT MOVING: pick the nearest heading to the one the
 * record already holds that it can actually step along, and restore the
 * position on every exit. The velocity is left from the last probe, or
 * cleared when none of the nine attempts finds one.
 *
 * $19692's sibling, and the differences are the back-up by four, the
 * entry heading being skipped, and a budget of nine. One call site, the
 * chase at $1973C. */
void sis_mini_turn(struct sis_mini_rec *rec);

/* $18FFA. Fill the arena: nine minis, three of each kind, each on a
 * free square inside the spawn box. Does nothing at all if any record is
 * still live, which is the whole of the guard. */
void sis_mini_spawn(void);

/* $1912C. Step every live mini once, on level 4 only: the chase flag
 * from the player slots, then one tick per record and a projection. */
void sis_mini_tick(void);

/* $199D6. Project a mini onto the screen, publishing its two world axes
 * on the way: the pair sis_pub_x and sis_pub_y is left holding them. */
void sis_mini_project(struct sis_mini_rec *rec);

/* $190EE. CLEAR EVERY MINI: all nine records dead and all nine motion
 * objects off the display list. The teardown the level change runs. */
void sis_mini_clear(void);

#endif /* SISYPHUS_MINI_H */
