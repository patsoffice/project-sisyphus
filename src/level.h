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

#include "romabi.h"   /* SIS_CT_ASSERT */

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
/* THE SIX LEVELS. Atari wrote this as a table of pointers to level
 * records and so do we: on the 68010 the six longs at $2BE00 ARE six
 * `struct sis_level_header *`, big-endian by the CPU, so the port
 * indexes the array and needs no accessor at all.
 *
 * WHERE IT LIVES IS THE LINKER'S PROBLEM, not the C's. ROM3 runs
 * inside Atari's image, so rom3.ld sets the symbol to $2BE00 and the
 * reads land on Atari's own bytes. The whole-program cartridge
 * RELOCATES the blob - tools/extents.py rewrites every long that
 * points back into it as `sis_level_data + delta` and sys1.ld drops it
 * in region A1, because $2BE00 is inside B2 and B2 is full of our code
 * - and src/cartdata.S defines the symbol there. Host builds get real
 * storage, which a fixture fills with real host pointers.
 *
 * NAME THE EDIT THAT MAKES THIS FAIL: drop rom3.ld's definition and
 * the ROM3 link has an undefined symbol; point it anywhere but $2BE00
 * and diff_16ec6 reads the wrong record. In the cartridge, before this
 * was a symbol at all, $400474 loaded $48780001 - our own `pea` opcode
 * read as a record pointer - and the first level draw took an address
 * error at $011FB2. */
extern struct sis_level_header *sis_level_data[6];

/* THE PEN TABLE, the run's other named table and the second global the
 * relocation forces. $1358C reads a byte from a level header's +$2A
 * stream and $1358E adds it to this base with `addi.l #$2BE18,D1`, so
 * those bytes are indices into here. $2BE18 is the blob at offset $18,
 * immediately after the six-long directory, and tools/extents.py emits
 * the label; see RUN_LABELS there.
 *
 * REACHED WITH SIS_OFF, because Atari hands $1A668 a 32-bit address as
 * its third argument and the port keeps that signature. On a host
 * SIS_OFF subtracts the image base, which is nonsense for a symbol
 * that is not in the image - acceptable only because no host test
 * links src/upload.c or src/framescroll.c, the two files that read
 * this. A host test that linked either would need real storage here
 * first. */
extern uint8_t sis_tile_pens[202];

/* The header a directory entry points at. */
struct sis_level_header {
    uint8_t keytab_ptr[4];  /* +$00 -> a long -> the tile-class table  */
    /* +$04, THE TILE-INDEX SOURCE for the $19 upload path, walked a
     * WORD at a time, one per painted row: $13552 adds this long to
     * the doubled index and $13596 then reads `move.w (A2)+,D1w` from
     * it. It was res_04 until $1344C was read. Only level 6's header
     * is ever used for it, because $1353E fetches the directory's
     * last long as an instruction literal rather than by index. */
    uint8_t tilesrc_ptr[4]; /* +$04 -> a word per row, the tile index */
    /* +$08, THE RUN BITS, one per strip record per band, sixteen to a
     * word. $1A462 reads this pointer ONCE, before the band loop, and
     * the stream then runs on across bands: every band consumes its
     * own run bits and then a patch list, so the words a band reads
     * depend on how many the bands before it did. That is why a fixture
     * cannot stage one band in isolation from the middle of a
     * level. */
    uint8_t bits_ptr[4];    /* +$08 */
    /* +$0C, THE RUN-LENGTH STREAM OF REFERENCE WORDS, which $18FD0
     * expands into sis_refs: `movea.l (0xC,A0),A0` off this same base,
     * then word pairs of a count and a value until a count of zero. A
     * byte pair quartet rather than a sis_ptr, like keytab_ptr above
     * and for the same reason: no scalar_storage_order on this
     * struct. */
    uint8_t refs_ptr[4];    /* +$0C -> the reference-word stream */
    /* +$10, THE LEVEL'S ORIGIN, signed, and the field $144E4 subtracts
     * from a scroll position before dividing by 16 to get a band. The
     * level entry sign-extends it into the long at $40097C and the
     * projection reads that long's low half, so this word is where the
     * camera total starts; see docs/level-format.md for the two values
     * it takes, $C0F0 and $C114. A byte pair rather than an int16_t
     * because this struct carries no scalar_storage_order, as the note
     * on `start` below says. */
    uint8_t origin[2];      /* +$10 */
    /* +$12, THE LEVEL-4 EXTRA, signed, and read by exactly two
     * routines, both gated on level 4. $16F5A adds it to the camera
     * total the +$10 origin set, and $16F76 shifts it right by three
     * and subtracts one to get the column the painter starts at. A
     * pixel span, then, since dividing by eight turns it into tiles,
     * and it is the one field that makes level 4 open partway along
     * its course rather than at the origin. */
    uint8_t extra[2];       /* +$12..$13 */
    /* +$14, AND ONE WORD PER PLAYER RATHER THAN TWO BYTES. $259F2
     * reads `move.w (0x0,A0,D0*0x1),D1w` with A0 at +$14 and D0 the
     * slot index doubled, then takes the axes out of that one word:
     * $259F6 `asr.w #8` and $259F8 `andi.w #$FF` for X, and a second
     * read at $25A0C with $25A10 `andi.w #$FF` for Y. A shift and a
     * mask off a word is what a `short` compiles to; a byte pair in
     * the source would have compiled to two `move.b`. This was
     * This stays a byte pair per slot, like every other field here,
     * because the struct carries no scalar_storage_order and a
     * uint16_t would be read in host order; what the note above
     * changes is the ACCESS, which is now one rd_be16 per slot and a
     * shift, rather than two byte reads we invented. */
    uint8_t start[2][2];    /* +$14  X in the high byte, Y in the low */
    uint8_t rows[2];        /* +$18  the row bound $1CB1A compares */
    /* +$1A, HOW MANY STRIP RECORDS ONE BAND PAINTS. $1A45A reads it
     * once, before the band loop, and $1A54A compares the run counter
     * against it, so the count is the same for every band of the
     * level. */
    uint8_t runs[2];        /* +$1A */
    /* +$1C, THE STRIP RECORDS THEMSELVES, eight bytes apiece, whose
     * layout is struct sis_strip_rec below, which $1AD54's port reads;
     * docs/level-format.md carries the same table with the ROM address
     * that settled each field. $1A4D0 re-reads
     * this pointer at the TOP OF EVERY BAND, so each band paints the
     * same records from the start; it is the bit stream at +$08 that
     * carries the per-band difference. */
    uint8_t runs_ptr[4];    /* +$1C */
    /* +$20, THE TABLE OF HEIGHT STREAMS, which a strip's `top & $1F`
     * indexes. $1AE44 adds this long to a register ALREADY HOLDING the
     * scaled index, so the field is the table's ADDRESS and the shape is
     * `tab + idx * 4` rather than `base + bias`; docs/level-format.md
     * records that the same instruction, read once without its other
     * operand, had it the other way round.
     *
     * THE MASK IS WIDER THAN THE DATA. Level 1's table holds 12 longs,
     * all that the $30 bytes between it and that level's strip records
     * allow, and `top & $1F` reaches 32. What a strip with a `top` above
     * 11 selects is not known; no level read so far has one. */
    uint8_t streams_ptr[4]; /* +$20 */
    /* +$24, HOW MANY ENTRIES THE TERRAIN CLASS TABLE HOLDS. $1A470
     * doubles it, adds sis_tsearch_bounds[0] (which $16F34 copied from
     * classtab_ptr below) and subtracts two, which lands on the LAST
     * entry rather than past it: the entries are words, and $1ABD4
     * binary-searches the inclusive range. */
    uint8_t classes[2];     /* +$24 */
    /* +$26, THE TERRAIN CLASS TABLE'S FIRST ENTRY. $16F34 copies this
     * long whole into sis_tsearch_bounds[0], where $1A470 computes the
     * far end from the entry count and $1ABD4 binary-searches between
     * them. A byte pair run rather than a pointer for the reason every
     * other field here is one: the struct carries no
     * scalar_storage_order. */
    uint8_t classtab_ptr[4];/* +$26 */
    /* +$2A, THE PEN SOURCE, walked a BYTE at a time: $16F76 takes one
     * per painted column, and $1344C's $19 path one per painted row,
     * from this base plus $4E plus the row. $1358C reads the byte and
     * $1358E adds it to $2BE18, the pen table just past the level
     * directory, so the byte is an INDEX and not a pen. */
    uint8_t pensrc_ptr[4];  /* +$2A -> a byte per row or column */
    /* +$2E, THE PER-COLUMN ROW BITS, and a field rather than `+ 0x2e`
     * because $266EE reaches it off this same base: `movea.l
     * ($400474),A0` then `lea ($2e,A0),A0` then `adda.w D1w,A0` with
     * the column doubled twice.
     *
     * CONFIRMED ON THE BOARD AND NOT ONLY FROM THE SHIFT. At frame 9000
     * of the playthrough the header is at $2DE1E and the longs from
     * +$2E read $2E358, $2E376, $2E394, $2E3B2 and on, ASCENDING BY $1E
     * EXACTLY: thirty-byte blocks, one per column, which at a bit per
     * row is 240 rows. $264AA reads a byte of one as
     * `*(ptr + (row >> 3))` and masks it with sis_firstbit[row & 7] to
     * find the first set row at or after the one it is on.
     *
     * THIRTY-SIX BECAUSE THAT IS THE COLUMN COUNT, the same $24 the
     * routine clamps to at $266D2 and the same length as sis_sightcol.
     * The three agreeing is why the count is not a guess. */
    uint8_t colbits[36][4]; /* +$2E  -> a 30-byte row bitmap per column */
};

SIS_CT_ASSERT(offsetof(struct sis_level_header, keytab_ptr) == 0x00);
SIS_CT_ASSERT(offsetof(struct sis_level_header, refs_ptr) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_level_header, start) == 0x14);
SIS_CT_ASSERT(offsetof(struct sis_level_header, rows) == 0x18);
/* THE TWO FIELDS $16EC6 READS, and each sits where a miscounted filler
 * would move it: `extra` is two bytes past `origin` and classtab_ptr
 * twelve past `rows`, so an res_1A of $0B or $0D puts the pointer where
 * nothing else asserts and the struct's size still agrees. */
SIS_CT_ASSERT(offsetof(struct sis_level_header, extra) == 0x12);
SIS_CT_ASSERT(offsetof(struct sis_level_header, classtab_ptr) == 0x26);
SIS_CT_ASSERT(offsetof(struct sis_level_header, tilesrc_ptr) == 0x04);
SIS_CT_ASSERT(offsetof(struct sis_level_header, pensrc_ptr) == 0x2A);
SIS_CT_ASSERT(offsetof(struct sis_level_header, colbits) == 0x2E);

/* THE 8-BYTE STRIP RECORD the header's +$1C points at, one per painter
 * call. IT WAS DELETED FROM HERE once, with the note that not one of its
 * fields had a reader; $1AD54's port is that reader, so it is back.
 *
 * FOUR OF THE SIX FIELDS ARE BYTES INSIDE WORDS, and two of those four
 * are SIGNED while the other two are not. $1AD6C and $1AD94 sign-extend
 * col0 and cspan with `ext.w`; $1AD8A and $1ADA2 mask row0 and rspan
 * with `andi.w #$FF`. Reading all four the same way is the mistake this
 * layout invites, and it stays invisible until a strip runs negative.
 *
 * THE SPANS ARE INCLUSIVE COUNTS. $1ADC8 and $1ADD8 compute the far end
 * as `(start - 1) + span`, so a span of 1 is a single cell and a span of
 * 0 sends the walk off the end of its axis - which is why
 * diff_1a444.rhai stages a real span rather than zero.
 *
 * BYTE PAIRS AND NOT AN int16_t for `base`, like every field of the
 * header above and for the same reason: neither struct carries
 * scalar_storage_order. */
struct sis_strip_rec {
    int8_t col0;            /* +$00, SIGNED */
    uint8_t row0;           /* +$01 */
    int8_t cspan;           /* +$02, SIGNED */
    uint8_t rspan;          /* +$03 */
    /* +$04, the height added to every sample of this strip, carrying
     * three flag bits with it: bit 1 asks sis_bank_select for an arm and
     * brings bits 2 and 3 along as the bank number. */
    uint8_t base[2];        /* +$04 */
    /* +$06, SIGNED. Bit 7 is a flag bit of its own, the low five bits
     * select the stream out of the header's +$20 table, and bits 5 and 6
     * pass into the bank request untouched. */
    int8_t top;             /* +$06 */
    /* +$07, read as the low byte of the same word: `& 7` is the walk
     * direction into sis_steps and `& 8` negates every sample. */
    uint8_t dir;            /* +$07 */
};

SIS_CT_ASSERT(sizeof(struct sis_strip_rec) == 8);
SIS_CT_ASSERT(offsetof(struct sis_strip_rec, base) == 0x04);
SIS_CT_ASSERT(offsetof(struct sis_strip_rec, dir) == 0x07);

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
