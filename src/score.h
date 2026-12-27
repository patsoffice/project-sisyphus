/* The score: $28608 adds to it, $285B0 awards it, $28624 draws it,
 * and $11AD8 puts the ten defaults back in the high score table.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SCORE_H
#define SISYPHUS_SCORE_H

#include <stdint.h>

struct sis_player_rec;

/* $28608. The slot to credit and the amount, which Atari's callers
 * push as a long. Five call sites, every one a bare `jsr`. */
void sis_score_add(struct sis_player_rec *rec, int32_t delta);

/* $285B0. The slot and the award number, which the ROM pushes as a
 * long and reads as a byte. Eight call sites, every one a bare
 * `jsr`. */
void sis_award(struct sis_player_rec *rec, int32_t award);

/* $28624. No arguments: the slots, the count and the request byte are
 * all cells. Two call sites, both bare `jsr`. */
void sis_score_upload(void);

/* $28E3C. Six longs, of which only the first is read whole. Three call
 * sites, all direct: $2866E in the upload above, $28310 in
 * sis_coin_line, and one in the credit text that is still Atari's. */
void sis_num_print(int32_t value, int32_t flags, int32_t col, int32_t row,
                   int32_t width, int32_t mode);

/* $28EB2. The same six longs as the printer above, and the same three
 * steps: this is $28E3C with sis_glyph_place as its tail. Seven call
 * sites, all direct, five of them in $10504. */
void sis_glyph_print(int32_t value, int32_t flags, int32_t col, int32_t row,
                     int32_t width, int32_t mode);

/* $28F28. The buffer address and a limit, both longs. One call site,
 * $28E84 in the printer above. */
void sis_num_trim(uint32_t buf, int32_t limit);

/* $28F62. Three longs read as words. Three call sites, one per call
 * site of the printer. */
void sis_num_place(int32_t col, int32_t row, int32_t mode);

/* $28FA0. The same three longs read as words, and the same descriptor:
 * this is $28F62's twin with the GLYPH blitter in place of the word
 * one. Two call sites, the JSR in $28EB2 and a `movea.l #,a5` at
 * $011B30 that reaches it through the entry patch. */
void sis_glyph_place(int32_t col, int32_t row, int32_t mode);

/* THE BLIT REQUEST $28F62 MADE, for a host vector to read. See
 * src/score.c for why the file keeps one. */
struct bios_blit;
extern struct bios_blit sis_score_blit;

/* AND THE ONE $28FA0 MADE, kept apart from it rather than shared. The
 * two routines stage DIFFERENT blitter entries, so one record would
 * answer for whichever ran last and its `n` would count both. */
extern struct bios_blit sis_glyph_blit;

/* $11AD8. The rank to start from, which Atari's callers push as a long
 * and the routine reads as its low byte. Two call sites, passing 0 and
 * 4. */
void sis_scores_default(int32_t rank);

#endif /* SISYPHUS_SCORE_H */
