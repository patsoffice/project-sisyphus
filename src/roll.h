/* $253BC and $121B8, the per-frame rolling chain. See src/roll.c for
 * why neither is in marble.c beside the dispatch that calls them. */

#ifndef SIS_ROLL_H
#define SIS_ROLL_H

struct sis_player_rec;

void sis_mark_footing(struct sis_player_rec *rec);
void sis_roll_frame(struct sis_player_rec *rec);

/* $12886. Exchanges the record's velocity pair, which is the whole
 * routine. */
void sis_swap_vel(struct sis_player_rec *rec);

/* $1286E. The same pair, exchanged AND negated: a quarter turn. Nothing
 * in Atari's program calls it; see the definition. */
void sis_turn_vel(struct sis_player_rec *rec);

#endif
