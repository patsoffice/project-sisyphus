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

/* One record of the pen stream the third argument walks. $1A6A6 and its
 * three siblings each refill with `count = *pp++` then `hi = *pp++ << 8`,
 * so the stream is pairs and this is the pair. */
struct sis_pen_run {
    uint8_t words;  /* +$00  how many words this pen covers */
    uint8_t pen;    /* +$01  the high byte added to each of them */
};

/* $2BE18, the 202 bytes between the level directory and the first level
 * header: 40 pen programs of one to five records apiece, each counting
 * out to a tile row's 36 words. A level's pen stream byte is the BYTE
 * OFFSET of the program to run, which is why the programs being
 * variable length costs nothing - there is no index to multiply.
 *
 * NAME THE EDIT THAT MAKES THIS FAIL: rom3.ld used to assign this
 * symbol Atari's address, so this declaration needed no definition and
 * every read went to the cartridge. Delete the array in
 * atari-assets/romdata_tilepens.h and the ROM3 link breaks. */
extern const struct sis_pen_run sis_tile_pens[101];

/* $2499A and $249DA, the leas at $1A678 and $1A67E. Bytes because the
 * decoder walks them as byte pointers in a0 and a5. Every word of
 * sis_tileword is reached; of sis_tilerun only words 1 to 4 are, and
 * word 0 carries Atari's $ABCD fill, which is the data saying so. */
extern const uint8_t sis_tileword[64];
extern const uint8_t sis_tilerun[10];

#endif /* SISYPHUS_TILE_H */
