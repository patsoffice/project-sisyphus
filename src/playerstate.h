/* playerstate.h - the player slot's per-tick state machine.
 *
 * $251DE walks the live slots and hands each one to $253EC, which is a
 * twelve-arm dispatch on the slot's mode byte. src/spawnpoint.c is the
 * walker's port and calls straight into this one. */
#ifndef SIS_PLAYERSTATE_H
#define SIS_PLAYERSTATE_H

#include "players.h"

void sis_player_step(struct sis_player_rec *rec);

#endif
