/* The palette-update queue: $26B66 pushes a set number and $26B88
 * drains the queue into color RAM.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ONE CELL, TWO ROUTINES. sis_dispq at $400408 is a cursor LONG and the
 * four bytes above it; the push writes at the cursor and advances, and
 * the drain walks back down to the floor and writes the palette set each
 * byte names. build/memmap.h carries the cell and its note.
 */
#ifndef SISYPHUS_PALETTE_H
#define SISYPHUS_PALETTE_H

#include <stdint.h>

/* $26B66. PUSH ONE PALETTE SET NUMBER onto the queue. The argument is a
 * word in the ROM and only its low byte is stored. */
void sis_palette_push(int16_t set);

#endif /* SISYPHUS_PALETTE_H */
