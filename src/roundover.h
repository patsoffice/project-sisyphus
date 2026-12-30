/* roundover.h - $16A20, the sequence between two rounds.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE IT IS THE INTERVAL AND NOT THE ROUND. round.c's
 * subject is $10504, the driver that runs one race; this is what
 * happens between two of them, and its only caller is gamestate.c's
 * state 4. Putting it in either would recompile a translation unit
 * whose codegen is already measured, and round.c is the longest
 * routine in the port.
 */
#ifndef SIS_ROUNDOVER_H
#define SIS_ROUNDOVER_H

void sis_round_over(void);

#endif /* SIS_ROUNDOVER_H */
