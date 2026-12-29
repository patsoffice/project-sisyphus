/* playerstate.h - the player slot's per-tick state machine.
 *
 * $251DE walks the live slots and hands each one to $253EC, which is a
 * twelve-arm dispatch on the slot's mode byte. src/spawnpoint.c is the
 * walker's port and calls straight into this one. */
#ifndef SIS_PLAYERSTATE_H
#define SIS_PLAYERSTATE_H

#include "players.h"

void sis_player_step(struct sis_player_rec *rec);

/* $13D38. Strings eight particles along a two-legged path from the
 * record to the drive that ate the marble. Answers 1 on the call
 * whose decrement of +$57 reaches zero, as the ring does. */
int32_t sis_trail_step(struct sis_player_rec *rec);

/* $13ADE. Lays eight particles around a shrinking ring, the marble
 * re-forming after a fall. Answers 1 on the call whose decrement of
 * the counter at +$57 reaches zero. */
int32_t sis_ring_step(struct sis_player_rec *rec);

#endif
