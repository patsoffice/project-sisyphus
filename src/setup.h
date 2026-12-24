/* $259B4: bring every live slot to its starting state for a level.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Spelled $259B4 rather than with a FUN_ tag because tools/audit.py
 * attributes a tag to the next declaration below it, and the next
 * declaration here is the routine itself.
 */
#ifndef SISYPHUS_SETUP_H
#define SISYPHUS_SETUP_H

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

#endif /* SISYPHUS_SETUP_H */
