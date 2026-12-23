/* The level's ROM data: the directory, the header it points at, and
 * the records the header points at.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * docs/level-format.md is the prose and the provenance - which
 * instruction reads each field, and which fields are not understood.
 * This is the layout the compiler can check.
 *
 * WHY THESE ARE STRUCTS AT ALL: a 1985 programmer declared them, built
 * the data as arrays of them, and the assembler wrote that into the
 * ROM. The port had been reaching the header as `at_u32(rec + 0x1Au)`
 * - a base and a hand-written offset, in five different files - and a
 * hand-written offset is a type that was never declared. Two of the
 * bugs this month were an offset read as the wrong thing.
 *
 * THE MEMBERS ARE BYTE ARRAYS, for the reason records.h gives at
 * length: the data is big-endian, the host tests build without
 * SIS_NATIVE_MEMBUS, and a `uint32_t` member read through a cast would
 * be right on the board and backwards in every host test. Byte arrays
 * force every read through rd_be16/rd_be32.
 *
 * NOTHING HERE IS SIZED. The header is open at the end and the strip
 * run is counted by a field, so only the offsets are asserted.
 */
#ifndef SISYPHUS_LEVEL_H
#define SISYPHUS_LEVEL_H

#include <stddef.h>
#include <stdint.h>

#include "records.h"   /* SIS_CT_ASSERT */

/* THE DIRECTORY IS AN ARRAY OF POINTERS TO THE HEADER, and in the
 * original source it was almost certainly written as one:
 *
 *     struct sis_level_header *levels[6];
 *
 * Six entries, one per race, each the address of that race's header.
 * Spelled as longs because the port reads it through rd_be32 rather
 * than casting. Found at $2BE00; the live pointer the game is using
 * sits in the cell the map calls sis_lvlrec.
 *
 * THE PLAYFIELD DATA STAYS IN ATARI'S ROMS, and that is a decision
 * rather than an accident. tools/extents.py CAN relocate it -
 * RELOC_RUNS cuts $2BE00-$2DE1D as `sis_level_data` and rewrites its
 * in-blob pointers - and nothing live uses that: board.c's own note
 * on the symbol says "nothing can reference it yet". It stays that
 * way for now. So every routine here reaches the directory and the
 * headers at their real addresses, which is what the ROM's own
 * instructions do - `movea.l ($0002BE14).l,A0` at $1353E, and
 * `addi.l #$2BE00` at $1A258 and $16EDE.
 *
 * ON THE ROM3 PATH THAT IS EXACTLY RIGHT: rom3.elf links at $030000
 * and up, so in build/romset-mod the directory and every header it
 * names are Atari's real bytes and an absolute read reaches them.
 *
 * A FULL CARTRIDGE LINK IS THE OTHER CASE and the one the decision
 * above defers. .text_c would occupy $2BE00, extents.py cuts only
 * $1D35F-$251DD so the headers past $2BEE2 are not in the image at
 * all, and board.c relocates the blob as sis_level_data and hands
 * board_level a SYMBOL for it. That path does not link today. When it
 * matters it is a question about where the data lives, not a reason
 * to thread a base back through a context. */
typedef uint8_t sis_level_dir[6][4];

/* The header a directory entry points at. */
struct sis_level_header {
    uint8_t keytab_ptr[4];  /* +$00 -> a long -> the tile-class table  */
    uint8_t pf_src[4];      /* +$04  level ROM start, the writer's     */
    uint8_t strip_bits[4];  /* +$08  one bit per strip, 16 to a word   */
    uint8_t ref_stream[4];  /* +$0C  (count,value) pairs, 0-terminated */
    uint8_t origin[2];      /* +$10  the origin -> the camera total,
                             *       whose low word the projection
                             *       adds; signed                      */
    uint8_t origin_up[2];   /* +$12  added to origin on LEVEL 5 only;
                             *       signed                            */
    uint8_t start[2][2];    /* +$14  per player: X high, Y low byte    */
    uint8_t rows[2];        /* +$18  height, and the reference count   */
    uint8_t strips[2];      /* +$1A  painter calls per band            */
    uint8_t strip_recs[4];  /* +$1C -> strips * sis_level_strip        */
    uint8_t stream_tab[4];  /* +$20 -> longs, indexed by top & $1F     */
    uint8_t search_count[2];/* +$24  entries in the +$26 table         */
    uint8_t search_tab[4];  /* +$26 -> the search-table pointer; +$24
                             *       counts its entries                */
    uint8_t pf_c[4];        /* +$2A  level ROM start                   */
    /* +$2E: a run of in-blob pointers, stride PER LEVEL. Not an array,
     * not sized, and deliberately not declared - see the doc. $19486
     * walks it from +$2A, four bytes at a time, biased by $400045C, so
     * pf_c may well be its first entry rather than a field of its own;
     * that is NOT established, so the walk there keeps its literal. */
};

SIS_CT_ASSERT(offsetof(struct sis_level_header, keytab_ptr) == 0x00);
SIS_CT_ASSERT(offsetof(struct sis_level_header, pf_src) == 0x04);
SIS_CT_ASSERT(offsetof(struct sis_level_header, strip_bits) == 0x08);
SIS_CT_ASSERT(offsetof(struct sis_level_header, ref_stream) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_level_header, origin) == 0x10);
SIS_CT_ASSERT(offsetof(struct sis_level_header, origin_up) == 0x12);
SIS_CT_ASSERT(offsetof(struct sis_level_header, start) == 0x14);
SIS_CT_ASSERT(offsetof(struct sis_level_header, rows) == 0x18);
SIS_CT_ASSERT(offsetof(struct sis_level_header, strips) == 0x1A);
SIS_CT_ASSERT(offsetof(struct sis_level_header, strip_recs) == 0x1C);
SIS_CT_ASSERT(offsetof(struct sis_level_header, stream_tab) == 0x20);
SIS_CT_ASSERT(offsetof(struct sis_level_header, search_count) == 0x24);
SIS_CT_ASSERT(offsetof(struct sis_level_header, search_tab) == 0x26);
SIS_CT_ASSERT(offsetof(struct sis_level_header, pf_c) == 0x2A);

#define SIS_LVLHDR_AT(f) ((uint32_t)offsetof(struct sis_level_header, f))

/* The header's +$1C entries, `strips` of them. Eight bytes, and the
 * four words are NOT four fields - the first two each split into a
 * pair of bytes. */
struct sis_level_strip {
    uint8_t col0;     /* +0  signed */
    uint8_t row0;     /* +1 */
    uint8_t cspan;    /* +2  signed; colN = (col0 - 1) + cspan */
    uint8_t rspan;    /* +3  rowN = (row0 - 1) + rspan */
    uint8_t base[2];  /* +4  added to every height; bit 1 and bits 2-3
                       *     also become painter flags */
    uint8_t top;      /* +6  signed; bit 7 is a flag, bits 0-4 pick a
                       *     stream out of the header's +$20 table */
    uint8_t mode;     /* +7  & 7 a direction, & 8 negates the height */
};

SIS_CT_ASSERT(sizeof(struct sis_level_strip) == 8);

/* THE SPAWN DIRECTORY, the same shape as the level directory: six
 * pointers, one per race, each to that race's spawn-point list, and in
 * the original source surely one array of points per race. Found at
 * $1EF1A. The terminator is an ENTRY, not a byte - FF FF FF then a pad
 * - so it occupies a whole record.
 *
 * THE POINT TYPE IS records.h's sis_respawn_pt, AND THERE USED TO BE A
 * SECOND ONE HERE. `struct sis_spawn_point` described the same four
 * bytes of the same table: x/y/cls/pad against tile_x/tile_y/attr/pad,
 * the same $FF terminator, the same `index * 8 + 4` tile convention,
 * the same $1EF1A. It had no users at all - a definition, a size
 * assert and a copy in docs/level-format.md - while sis_respawn_pt is
 * read by respawn.c, romdata.py and the generated lists. Two names for
 * one record is how the wrong one eventually gets picked, so the
 * unused name went. */
typedef uint8_t sis_spawn_dir[6][4];

#endif /* SISYPHUS_LEVEL_H */
