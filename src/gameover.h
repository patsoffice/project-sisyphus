/* $18A88, the game-over page. Its own unit on purpose: see the note
 * at the top of src/gameover.c before merging it into another. */
#ifndef SISYPHUS_GAMEOVER_H
#define SISYPHUS_GAMEOVER_H

/* $18A88. The GAME-OVER page, not the per-level one: $118D2,
 * sis_bonus_show in src/score.c, is that. One call site, $113D0's
 * `case 6`, and no arguments. It pays each finished slot a bonus of
 * the clock's seconds times 1000 plus 20000 less the losses'
 * thousands, 250 at a time into +$BC. */
void sis_final_tally(void);

#endif /* SISYPHUS_GAMEOVER_H */
