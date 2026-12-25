/* $12F44: the drive records' start and stop.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_DRIVE_H
#define SISYPHUS_DRIVE_H

#include <stdint.h>

#include "mobrec.h"

/* $12F44. THREE ARGUMENTS and two sub-ops.
 *
 * `op` is a long of which only the low byte is read, sign-extended: 0
 * starts the record, 1 stops it, and everything else, negative or above
 * 1, returns without touching anything.
 *
 * `arg` is read by sub-op 0 alone, and stored whole at +$3A. $12DFA
 * takes it either from the spawn entry's own long or from one of four in
 * a randomly chosen bank, so the two sub-ops do not share a parameter so
 * much as take turns with the stack slot.
 *
 * WHY THIS IS NOT A PAIR OF FUNCTIONS. The two sub-ops share nothing but
 * the record and the dispatch, so splitting them would read better than
 * the ROM does; the 6 call sites pass a literal 0 or 1 and a compiler
 * would inline either half. The arity is Atari's, though, and a shim has
 * to match it, so the split would have to be undone at the boundary. */
void sis_drive_op(struct sis_drive_rec *rec, int32_t op, int32_t arg);

#endif /* SISYPHUS_DRIVE_H */
