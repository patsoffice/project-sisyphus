/* Sisyphus tile uploader, row painter, and bitstream decoder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * The 1344C uploader, 16F6C painter, and shared 1A668 decoder.
 * Memory is one flat byte image with 32-bit offsets; the
 * playfield is an 8KB word buffer the same size as the cleared
 * window.
 *
 * Slapstic window switches stay with the caller, and that is a
 * policy rather than a convenience: docs/hw-seam-audits.md
 * forbids any ported module from reading $080000-$087FFF,
 * because live reads there drive the bank FSM. Every banked
 * input enters as caller-supplied bytes. The two ROM routines
 * that do the banking are therefore not ported and should not
 * be: $2FFB8 masks interrupts, arms the chip with a dummy read
 * at $080000 and then reads $80080 + n * 32, while $2FF40 reads
 * $87A28 and writes $87A48 + n * 2, which is the switch itself.
 */
#ifndef SISYPHUS_TILE_H
#define SISYPHUS_TILE_H

#include <stdint.h>

#include "bios.h"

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

/* THE DECODER'S TWO TABLES AND NOTHING ELSE.
 *
 * `mem`, `tilebit` and `penbase` all stood here. The base went the way
 * every base in this tree went; the other two were the ROM's own
 * $800E4 and $2BE18, added as addi.l immediates at all four decode
 * sites, so neither was ever a caller's choice - see the note at the
 * head of tile.c.
 *
 * tA and tB stay, and they are the same kind of thing: $1A678 and
 * $1A67E are leas of two constants, so Atari does not pass them
 * either. They are parameters so a host fixture can stage its own
 * tables and exercise the decoder's arms; tile.c's own note on
 * sis_decode_tile records that. */
struct sis_tilemem {
    const uint8_t *tA;
    const uint8_t *tB;
};

/* THE TWO STREAM BASES, AND BOTH ARE INSTRUCTION LITERALS. Every
 * decode in tile.c adds a tile WORD to the first and a pen BYTE to the
 * second, and all four sites spell them as addi.l immediates: $16FFC
 * and $1359A add $800E4, $16FF0 and $1358E add $2BE18. These were the
 * two fields above - board_rsp.c wired them to exactly these values
 * and the fixtures to $100, $200, $1000 and $2000, four invented bases
 * for two constants.
 *
 * DECLARED IN THE HEADER so a fixture can stage its streams where the
 * routine reads them. That is the whole reason: a test that stages at
 * its own base and hands it in tests the port against itself.
 *
 * NOT MAP CELLS, for two different reasons. $800E4 is inside the
 * $80000 access window, which is hardware the map's cell kinds do not
 * describe; $2BE18 is ROM data whose only established length is that
 * it starts where sis_level_dir's six longs end and is indexed by an
 * unsigned byte. */
#define SIS_TILE_BITS_ADDR 0x800E4u
#define SIS_TILE_PENS_ADDR 0x2BE18u

/* `sis_paint_rows` WAS DECLARED HERE AND WAS A SECOND PORT of
 * $16F6C's row loop - see the note where its body used to be in
 * tile.c. This header's own description of it said the loop "is
 * written out again" in sis_16f6c, which is what a duplicate is. */

/* The request's data block is bytes, not words: $13490 reads the
 * width with move.b (A2),D3b and the span with move.b (A5),D4b
 * where A5 is A2 + 1, then addq.l #2,A2 puts the payload words at
 * A2 + 2. `rec` points at that block and `recaddr` is the same
 * block's address in the emulated image, whose low word is the
 * $19 path's tile index: $13544 takes it with move.w A2w,D0w,
 * from the register rather than through it. */
struct sis_upreq {
    const uint8_t *rec;
    uint32_t recaddr;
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

/* Run one upload request (FUN_0001344C): row-window paint plus
 * the tail table copy. Returns rows painted, 0 when idle. The
 * $19 path reads its tile and pen tables through the level-6
 * header.
 *
 * The row offset is 16-bit: $134B2 moves the shifted scroll
 * delta into D6w and everything after is word wide and wraps
 * there, so a large scroll delta does not widen the window. The
 * row count is narrower still, a byte, since $13530 takes it
 * through D4b.
 *
 * tests/phosphor/diff_1344c.rhai pins the raw path on the board.
 * The $19 path is not pinned there: it reads its tile stream
 * from inside the Slapstic window, which no ported module may
 * touch and which reads open bus in that machine. */
/* NO `lvl6`. It was a uint32_t header base the caller supplied, where
 * $1353E is `movea.l ($0002BE14).l,A0` - sis_level_dir's last long,
 * read as an instruction literal. */
int sis_upload(uint16_t *play, const struct sis_tilemem *m,
               const struct sis_upreq *q, int *d6);

/* The $16F6C painter's wrapper (FUN_00016F6C). Reads the tile
 * and pen table pointers out of the level header, paints a run
 * of rows through the decoder, and in state 4 shifts the whole
 * run back by one row.
 *
 * The state-4 adjustment is one value, (header[+$12] >> 3) - 1
 * as a word, applied three ways: the tile table advances that
 * many words, the pen table that many bytes, the row count goes
 * from $20 to $21, and the first row steps back one row with the
 * same wrap the loop uses. The ROM reaches $A01F86 that way
 * rather than naming it.
 *
 * The loop is sis_paint_rows's loop, but it is written out again
 * here: that function takes host-order arrays while the ROM
 * reads big-endian words out of the image, and bridging the two
 * would hide which side each word came from. */
/* NO CONTEXT. struct sis_paintreq stood here with hdrptr, state,
 * tilebase and penbase, and all four were port-invented: the first two
 * are sis_lvlrec and the level word, read absolutely at $16F70 and
 * $16FAC, and the other two are the addi.l immediates $800E4 and
 * $2BE18 at $16FFC and $16FF0. Only the host fixtures ever filled
 * them, which is the shape struct sis_sight's four zeroed cells had. */
void sis_16f6c(uint16_t *play, const struct sis_tilemem *m, int *d6);

/* Row-table zeroer (FUN_00016E8E). Walks screen rows from
 * `start` up to but not including $1E, and zeroes 36 words from
 * column 3 of each. $10504 calls it with 4.
 *
 * The 36 is SIS_TILE_WORDS: one tile row's worth per screen row.
 * Addresses come from the BIOS video seam rather than a flat
 * playfield pointer, because the ROM resolves each row through
 * $37E4 and the layout the mode word picks is part of where the
 * words land.
 *
 * The row counter is a byte and the loop exits on equality, so a
 * start above $1E wraps the counter all the way around before
 * stopping. The inner count is a do-while, so every visited row
 * gets all 36 words whatever the start. */
void sis_16e8e(int8_t start);

#endif
