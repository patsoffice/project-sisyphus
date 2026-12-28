/* proxwalk.h - $29CCE, the marble against every drive record.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_PROXWALK_H
#define SISYPHUS_PROXWALK_H

struct sis_player_rec;

/* $29CCE. Walk all 25 drive records and resolve this one against each,
 * switching on the record's `flavor`: 55 reachable values, forty arms,
 * and five kinds of outcome.
 *
 * THE CALLER IS WHAT MAKES THE FLAGS AN OUTPUT. src/roll.c clears
 * sis_bounce_x and sis_bounce_y before calling and this routine's own
 * tail consumes them, restoring the position pair from sis_save_x and
 * sis_save_y and negating the matching velocity long. Most arms do
 * nothing else: they raise one flag or both and leave.
 *
 * `cls` IS BOTH AN INPUT AND THE LOOP'S CONTROL. The entry value is
 * read and the field CLEARED before the walk starts; an arm that fires
 * writes the flavor it matched there, and a value outside the continue
 * set ends the walk at that record. The tail then compares the entry
 * value against the final one and asks for cue $43 on an edge into the
 * nine-flavor set, $44 on an edge out of it.
 *
 * IT CAN RETURN WITHOUT REACHING THAT TAIL. Every arm that calls
 * sis_plane_hit leaves through the epilogue when the answer is non-zero,
 * which skips the cue pair AND the flag consumption: a marble the plane
 * walker killed is not also bounced. */
void sis_proxwalk(struct sis_player_rec *rec);

#endif /* SISYPHUS_PROXWALK_H */
