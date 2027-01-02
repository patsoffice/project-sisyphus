/* The score: $28608 adds to it, $285B0 awards it, $28624 draws it,
 * and $11AD8 puts the ten defaults back in the high score table.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SCORE_H
#define SISYPHUS_SCORE_H

#include <stddef.h>
#include <stdint.h>

#include "romabi.h"

struct sis_player_rec;

/* ONE HIGH SCORE ENTRY, as BOTH tables pack it. $41C8 writes a score
 * as a long at +$0 and three characters at +$4 into the BIOS record at
 * sis_bios_hirec, and sis_defscores holds ten of the same eight bytes
 * in ROM: $12048 compares the longs of one against the other and
 * $1202C compares their initials byte by byte, which is what says the
 * two layouts are one layout.
 *
 * THE PAD IS A TERMINATOR AND THE BIOS DOES NOT WRITE IT. $41C8 stops
 * after the third character, so a caller that copies the initials out
 * on a NUL - $1211C is one - depends on the byte already being zero.
 * On the board the BIOS owns that buffer and leaves it so; in ROM the
 * defaults carry their own. */
struct sis_hiscore_rec {
    uint32_t score;    /* +$0 */
    char initials[3];  /* +$4 */
    uint8_t pad;       /* +$7, the NUL a copy loop stops on */
} __attribute__((aligned(2))) SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_hiscore_rec) == 8);
SIS_LAYOUT_ASSERT(offsetof(struct sis_hiscore_rec, initials) == 4);
SIS_LAYOUT_ASSERT(offsetof(struct sis_hiscore_rec, pad) == 7);

/* $1EEA0, carried by tools/romdata.py: the ten defaults $11AD8 puts
 * back and $11FF8 compares the live table against. Atari's own
 * initials. The map's note on sis_bios_hirec says a ROM cell cannot be
 * a record array; this is that array. */
extern const struct sis_hiscore_rec sis_defscores[10];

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

/* $11FF8. One long, of which the last byte is read: the rank a score
 * was just inserted at, or -1 for none. Three call sites, all direct:
 * $11B86 and $11FE6 in the attract sequencer and $115C4 in $11452. */
void sis_scores_show(int32_t inserted);

/* The bonus panel's blit requests, one per finished player. */
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_bonus_blit;
#endif

/* $118D2. The bonus panel between races: pay each finished player for
 * the seconds left on the clock, and take the screen over to say so. */
void sis_bonus_show(void);

/* $28FA0. The same three longs read as words, and the same descriptor:
 * this is $28F62's twin with the GLYPH blitter in place of the word
 * one. Two call sites, the JSR in $28EB2 and a `movea.l #,a5` at
 * $011B30 that reaches it through the entry patch. */
void sis_glyph_place(int32_t col, int32_t row, int32_t mode);

/* THE BLIT REQUEST $28F62 MADE, for a host vector to read. See
 * src/score.c for why the file keeps one. */
struct bios_blit;
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_score_blit;
#endif

/* AND THE ONE $28FA0 MADE, kept apart from it rather than shared. The
 * two routines stage DIFFERENT blitter entries, so one record would
 * answer for whichever ran last and its `n` would count both. */
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_glyph_blit;
#endif

/* $11AD8. The rank to start from, which Atari's callers push as a long
 * and the routine reads as its low byte. Two call sites, passing 0 and
 * 4. */
void sis_scores_default(int32_t rank);

#endif /* SISYPHUS_SCORE_H */
