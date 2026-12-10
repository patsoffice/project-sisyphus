/* Sisyphus tile uploader, row painter, and bitstream decoder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * The 1344C uploader, 16F6C painter, and shared 1A668 decoder.
 * Memory is one flat byte image with 32-bit offsets; the
 * playfield is an 8KB word buffer the same size as the cleared
 * window. Slapstic window switches stay with the caller: these
 * routines only touch playfield RAM and the request record.
 */
#ifndef SISYPHUS_TILE_H
#define SISYPHUS_TILE_H

#include <stdint.h>

#define SIS_TILE_WORDS 36
#define SIS_PLAY_WORDS 0x1000

/* The decoder's (FUN_0001A668) low-pen accumulator threads
 * across calls inside one row run exactly like the ROM data
 * register: the caller owns it and inits it once. Zero
 * matches a freshly primed stream; every covered stream
 * reprimes through its flag path. */
void sis_decode_tile(uint16_t *dest, const uint8_t *bits,
                     const uint8_t *pen, const uint8_t *tA,
                     const uint8_t *tB, int *d6);

struct sis_tilemem {
    const uint8_t *mem;
    uint32_t tilebit;
    uint32_t penbase;
    const uint8_t *tA;
    const uint8_t *tB;
};

/* Paint nrows playfield rows of 36 words each. Tiles and pens
 * select the bitstream and pen stream per row; rows advance 64
 * words with the ROM wrap past the window end. */
void sis_paint_rows(uint16_t *play, unsigned base,
                    const int16_t *tiles, const uint8_t *pens,
                    unsigned nrows, unsigned start,
                    const struct sis_tilemem *m, int *d6);

struct sis_upreq {
    const uint16_t *rec;
    const uint16_t *tail;
    int gate;
    int path;
    int col;
    int rowoff;
    int scroll;
    int lvlscroll;
    int page;
    uint16_t *copyp;
};

/* Run one upload request: row-window paint plus the tail table
 * copy. Returns rows painted, 0 when idle. The $19 path reads
 * its tile and pen tables through the level-6 header exactly
 * like the ROM pending the GUI addressing check. */
int sis_upload(uint16_t *play, const struct sis_tilemem *m,
               uint32_t lvl6, const struct sis_upreq *q, int *d6);

#endif
