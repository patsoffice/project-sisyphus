/* gamestate.h - the master state machine at $400390. */
#ifndef SISYPHUS_GAMESTATE_H
#define SISYPHUS_GAMESTATE_H

/* $1101E: dispatch one tick of the master state machine.
 *
 * Reads sis_master and runs that state's arm, then leaves sis_master
 * holding whatever state the arm chose. States outside 0..6 do nothing
 * at all: the ROM bounds its jump table SIGNED, and the tail every arm
 * falls to is a bare return rather than a call. */
void sis_game_step(void);

#endif /* SISYPHUS_GAMESTATE_H */
