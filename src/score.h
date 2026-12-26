/* The score: $28608 adds to it, $285B0 awards it, $28624 draws it.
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
 * sites, all direct: $2866E in the upload above, and two in the coin
 * and credit text that are still Atari's. */
void sis_num_print(int32_t value, int32_t flags, int32_t col, int32_t row,
                   int32_t width, int32_t mode);

/* $28F28. The buffer address and a limit, both longs. One call site,
 * $28E84 in the printer above. */
void sis_num_trim(uint32_t buf, int32_t limit);

/* $28F62. Three longs read as words. Three call sites, one per call
 * site of the printer. */
void sis_num_place(int32_t col, int32_t row, int32_t mode);

/* THE BLIT REQUEST $28F62 MADE, for a host vector to read. See
 * src/score.c for why the file keeps one. */
struct bios_blit;
extern struct bios_blit sis_score_blit;

#endif /* SISYPHUS_SCORE_H */
