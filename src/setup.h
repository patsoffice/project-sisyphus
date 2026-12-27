/* $259B4: bring every live slot to its starting state for a level,
 * and $10456, which does the same for a whole game.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Spelled $259B4 rather than with a FUN_ tag because tools/audit.py
 * attributes a tag to the next declaration below it, and the next
 * declaration here is the routine itself.
 */
#ifndef SISYPHUS_SETUP_H
#define SISYPHUS_SETUP_H

#include <stdint.h>   /* sis_rspawn's sub-op is a long on the ROM's stack */

/* NO ARGUMENTS, which is Atari's own arity and not a simplification:
 * Ghidra reads $259B4 as `undefined FUN_000259b4(void)` and the routine
 * reads nothing off its frame. Everything it works from is a named cell
 * in the generated map. See src/setup.c for the instruction that
 * settles each one. */
void sis_setup(void);

/* ONE ARGUMENT, which is Atari's: $25B44 reads the record off the frame
 * at $C(SP) and the two table addresses are literals in the body, not
 * parameters. */
struct sis_player_rec;
void sis_rose_seed(struct sis_player_rec *rec);

/* ONE ARGUMENT TOO, from $2591C's `movea.l (0x8,SP),A2` past the pushed
 * A2. The five cells it works through - sis_respawn_x, sis_respawn_y,
 * sis_respawn_attr, sis_tile_x and sis_tile_y - are absolutes in the
 * body, so they are variables here and not parameters. */
/* $2637A, the forward pass: the nearest free point of the record's own
 * group, within $300 of where it last was.
 *
 * CONST BECAUSE IT ONLY READS THE RECORD: the group at +$1D and the two
 * tile words at +$32 and +$34, and nothing else. The answer leaves
 * through the same three map cells $262B2 uses, and leaving them alone
 * is how it reports that it found nothing. */
void sis_rnear(const struct sis_player_rec *rec);

/* $262B2, the spawn-point search. It answers through sis_respawn_x,
 * sis_respawn_y and sis_respawn_attr rather than a return value, which
 * is the ROM's own interface and the reason sis_rsetup reads those three
 * cells back on the next three lines. */
void sis_rfind(const struct sis_player_rec *rec);

void sis_rsetup(struct sis_player_rec *rec);

/* $25BAE. The sub-op is a LONG on the ROM's stack and a byte in the
 * routine, so the parameter is wide and the port narrows it. */
void sis_rspawn(struct sis_player_rec *rec, int32_t subop);

/* $25C74. The impact: an amount added to the countdown, and one of two
 * animations started by where the pair at +$56 and +$57 then stands.
 * THE NAME IS OURS, as the ROM's two call sites agree on nothing but
 * the record; setup.c says what each arm does. */
void sis_impact(struct sis_player_rec *rec, int32_t amount);

/* $10456. No arguments and no answer: both player slots brought to a
 * playable state by sis_nslots, each HUD record's style set, and nine
 * cells cleared. Two call sites. */
void sis_game_start(void);

/* $1A236. No arguments and no answer: the level back to the first,
 * sis_lvlrec pointed at its header, the screen down, then $16F6C and
 * $1A41E. Two call sites, in $1A00A and $1A1E0. */
void sis_round_reset(void);

/* $10392. No arguments and no answer: every record in the six mob
 * arrays freed and stamped with its own index, and the drive records'
 * position pair and flavor cleared as well. Two call sites, in
 * $1052A and $1476E. */
void sis_records_free(void);

/* $16EC6. No arguments and no answer: the level's header pointer, its
 * two bank requests, the terrain search's near end and the camera
 * total all published from the level word, with $18FD0 and $1A444 run
 * in between. One call site, in $10504. */
void sis_level_enter(void);

#endif /* SISYPHUS_SETUP_H */
