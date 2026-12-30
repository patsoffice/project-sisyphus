/* $26F3E: build the motion-object display list for one frame.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ONE ROUTINE, AND IT IS THE WHOLE FRAME'S DRAWING. It boxes every
 * queued object through $1B12A, sorts the queue back to front with three
 * $1A7A8 passes, flips to the motion-object page the hardware is not
 * showing, and then walks the queue a second time turning each entry
 * into motion objects.
 *
 * EIGHTEEN ARMS OVER TEN RECORD TYPES. The kind byte picks the arm and
 * the arm picks the record array, which is the same dispatch $1B12A
 * makes for the same bytes; display_mob.c's sis_mob_box is the other
 * half of it and the two agree kind for kind.
 *
 * SIXTEEN OF THE EMITS ARE INLINE IN THE ROM. Atari's own code calls
 * $1A8D2 for twenty of them and open-codes the other sixteen as four
 * cursor read-modify-writes each, which is why this routine is 4,818
 * bytes. They are one static helper here: the four writes are identical
 * every time and only the three words differ.
 */

#ifndef SISYPHUS_DISPLAY_LIST_H
#define SISYPHUS_DISPLAY_LIST_H

#include <stdint.h>

/* $26F3E. No arguments and no answer: every address it touches is an
 * immediate in the instruction stream, which is why the call shape is a
 * bare `jsr` at both of its sites in $10504. */
void sis_display_build(void);

/* $20F64 and $20F92, carried by tools/romdata.py: one sprite code and
 * one signed row offset per animation frame of the kind 6 tail, both
 * read with the same index. A code of $FFFF draws nothing, which is
 * what the first three hold.
 *
 * 23 ENTRIES, AND THE INDEX CANNOT LEAVE THEM. $27B0A draws the tail
 * only for the script at $2227A, which holds 23 frame pointers before
 * its terminator. */
extern const uint16_t sis_kind6_code[23];
extern const int8_t sis_kind6_rowbias[23];

#endif /* SISYPHUS_DISPLAY_LIST_H */
