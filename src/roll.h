/* $121B8, the per-frame rolling shell. See src/roll.c for why it is
 * not in marble.c beside the dispatch that calls it. */

#ifndef SIS_ROLL_H
#define SIS_ROLL_H

struct sis_player_rec;

void sis_roll_frame(struct sis_player_rec *rec);

#endif
