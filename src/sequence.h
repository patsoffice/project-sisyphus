/* sequence.h - the animation sequence a record plays, and who picks it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY THIS IS NOT IN actor.c, which is where the rest of the state
 * machine lives: tests/test_actor.c stubs $15460 so that its groups can
 * read what the WALKER did to a record's cursor and tick. Linking the
 * real picker would reset both on the way out and the groups would have
 * nothing left to see. The picker is checked instead against the ROM, by
 * tests/phosphor/diff_15460.rhai, over 258 vectors.
 */
#ifndef SISYPHUS_SEQUENCE_H
#define SISYPHUS_SEQUENCE_H

struct sis_actor_rec;

/* WHERE A STOPPED ACTOR'S SEQUENCE RESTARTS, the literal long at $151C6
 * and again at $151DE. Both the compare and the store, which is why it is
 * one name: a port that spelled only the store would still agree with
 * every fixture, because the compare's job is to make the arm idempotent
 * rather than to decide anything.
 *
 * AND $14CC4 AND $14CCA, which plant it in both fields when a record is
 * spawned. Three sites rather than two, so the name covers the whole
 * life of the field: a spawn writes it, the stop arm compares against it
 * and writes it back. */
#define SIS_ACTOR_ANIM_REST 0x20C18u

/* THE OTHER TWELVE SEQUENCES $15460 CHOOSES BETWEEN, all of them literal
 * operands in its arms rather than entries in any table: there is
 * nothing at these addresses for romdata.py to transcribe, because the
 * routine stores the address and never reads through it. The walk at
 * $149A8 is what follows them.
 *
 * NAMED FOR WHAT DECIDES THEM AND NOT FOR WHAT THEY SHOW. Modes 0 and 3
 * pick by the sign of the step they just chose, so those four carry an
 * axis and a sign; mode 4 picks by the sign of whichever of its two
 * longs has the larger magnitude, so those four carry the same; and the
 * remaining four belong to one mode each and are named for it. Watching
 * the screen would say what the sequences draw, and that is a different
 * claim from the one made here. */
#define SIS_ACTOR_ANIM_X_POS 0x20C48u
#define SIS_ACTOR_ANIM_X_NEG 0x20CB4u
#define SIS_ACTOR_ANIM_Y_POS 0x20C6Cu
#define SIS_ACTOR_ANIM_Y_NEG 0x20C90u
#define SIS_ACTOR_ANIM_MODE1 0x20CD8u
#define SIS_ACTOR_ANIM_MODE2 0x20D64u
#define SIS_ACTOR_ANIM_MODE5 0x20E28u
#define SIS_ACTOR_ANIM_MODE6 0x20D6Cu
#define SIS_ACTOR_ANIM_M4_X_POS 0x20DD8u
#define SIS_ACTOR_ANIM_M4_X_NEG 0x20E14u
#define SIS_ACTOR_ANIM_M4_Y_POS 0x20DECu
#define SIS_ACTOR_ANIM_M4_Y_NEG 0x20E00u

/* THE STEP MODES 0 AND 3 TAKE, in whole cells on whichever axis is not
 * yet aligned: $154DA and $154E2 are `moveq` of -8 and 8 and nothing
 * scales them further, the store at $15514 shifting each into the high
 * word of a velocity. */
#define SIS_ACTOR_CHASE_STEP 8

/* WHERE MODE 0 AND 3 READ THE ACTOR'S CELL, which is a SHIFT and not a
 * field: $154B0 and $154BA both load a position and `asr.l` it by this,
 * giving the whole-cell coordinate the path's stops are spelled in. */
#define SIS_ACTOR_CELL_SHIFT 0x13

/* HOW FAR INTO A SEQUENCE MODE 2 WILL REWIND, in four-byte entries:
 * $155AE compares against 4 with the cursor's distance from home, and
 * under that it sets the step to -1 rather than 1. */
#define SIS_ACTOR_REWIND_WITHIN 4


/* $15460. Pick the animation sequence the record's mode calls for, start
 * its cursor at the beginning and reset the pace. Every arm of $15148
 * ends here and three of them do nothing else. */
void sis_actor_sequence(struct sis_actor_rec *rec);

#endif /* SISYPHUS_SEQUENCE_H */
