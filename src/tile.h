/* $1A668, the bitstream tile-row decoder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_TILE_H
#define SISYPHUS_TILE_H

#include <stdint.h>

/* $1A668: decode one tile row's 36 words out of a packed bitstream into
 * the playfield. Three longs, in the ROM's own order - the playfield
 * destination, the bitstream, and the run-length pen stream whose value
 * byte becomes the high byte of every word emitted.
 *
 * `bits` MUST BE EVEN. $1A690 reads it with `move.l (A3)`, which faults
 * on an odd address, and the pointer only ever advances by two. */
void sis_decode_tile(uint32_t dest, uint32_t bits, uint32_t pen);

#endif /* SISYPHUS_TILE_H */
