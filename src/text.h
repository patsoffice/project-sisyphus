/* The BIOS text descriptors: $28580, which points the four of them at
 * their string buffers.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * FOUR DESCRIPTORS AND FOUR BUFFERS, paired once at startup and never
 * repaired. sis_printdesc at $400410 is the one $286B0 prints a loose
 * string through, sis_textdesc at $40041C and sis_coindesc at $400428
 * belong to the attract text and the coinage line, and sis_blitdesc at
 * $400434 is what $286EE formats a number into. Each descriptor's +2 is
 * the address of its own buffer, which is the whole of what this file
 * does so far.
 */
#ifndef SISYPHUS_TEXT_H
#define SISYPHUS_TEXT_H

#include <stdint.h>

#include "countdown.h"   /* struct sis_timer */

/* $28580. No arguments and no answer: clear the alpha layer through the
 * BIOS, then write each of the four descriptors' text pointers. Four
 * call sites. */
void sis_text_init(void);

/* $286B0: copy the string `table` points at into sis_printdesc's
 * buffer, stage the position pair, and ask the word blitter.
 *
 * THE ARGUMENT IS A POINTER TO A POINTER, which is Atari's signature
 * and not a convenience: every caller passes the address of an entry
 * in one of textdesc.h's string tables and this routine dereferences
 * it. Passing the string itself would print the first four bytes of
 * its address. */
void sis_print_string(const char *const *table, int32_t col, int32_t row,
                      int32_t mode);

/* $283C2: blank three words at each margin of all thirty rows, then
 * draw one score box, or two when sis_nslots is not 1. */
void sis_border_draw(void);

/* $286EE: clamp a timer's seconds to 99, format them two digits
 * wide into the blit descriptor, and blit them at the column the
 * selector picks. Selector 3 is the global clock. */
void sis_timer_show(const struct sis_timer *t, int32_t slot);

/* $28FDE: place the blit descriptor's text at a column and row and ask
 * the word blitter for it, with the descriptor and the attribute both
 * fixed. Nothing live in Atari's program reaches it; see the
 * definition. */
void sis_blit_at(int32_t col, int32_t row);

/* $28E00: format a value as hex into the blit descriptor's buffer and
 * place it at a column and row. Dead on Atari's cartridge, and its one
 * BIOS call is an argument short; see the definition. */
void sis_hex_place(int32_t value, int32_t width, int32_t col, int32_t row);

/* $23C2C, $23CA4, $23C44 and $23C74, carried by tools/romdata.py.
 * $28430 reads a column, a row and a glyph at one index to draw a
 * score box outline: twelve cells, once for one player and twice for
 * two, which is why the row and glyph tables repeat and why the
 * two-player columns are the one-player columns six either side. */
extern const uint16_t sis_bordercol1[12];
extern const uint16_t sis_bordercol2[24];
extern const uint16_t sis_borderrow[24];
extern const uint16_t sis_borderglyph[24];

#endif /* SISYPHUS_TEXT_H */
