/* How the ROM's data is spelled in C: order, packing and the assert.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NOT A PLACE FOR RECORD TYPES. What is here is the vocabulary a port
 * needs to describe any ROM field at all: the compile-time assert that
 * pins an offset, the two attributes that put a struct in the 68010's
 * byte order, and the one field shape that is a 68010 arithmetic
 * convention rather than a record. A struct describing some array's
 * element belongs with the routine that reads it, not here and not in
 * a shared tower of records.
 *
 * This file exists because src/records.h held these four things along
 * with twenty-two record structs, seventeen of which had no caller
 * left once the ports moved to old-ports/. The structs went with them;
 * the vocabulary could not, because level.h, romdata.h and
 * scriptdata.h spell their own layouts with it.
 */
#ifndef SISYPHUS_ROMABI_H
#define SISYPHUS_ROMABI_H

#include <stddef.h>
#include <stdint.h>

/* A compile-time assert that -std=c99 accepts: C11's _Static_assert is
 * not available and -Wpedantic would object to it as an extension. The
 * negative array size is the classic idiom; the counter below keeps
 * the typedef names distinct and nothing ever refers to them. */
#define SIS_CT_JOIN2(a, b) a##b
#define SIS_CT_JOIN(a, b) SIS_CT_JOIN2(a, b)
/* __COUNTER__ AND NOT __LINE__, and the difference is not cosmetic:
 * __LINE__ is unique within ONE file and these asserts live in headers
 * that are included together. src/level.h's first three landed on the
 * same line numbers as three of records.h's and the build failed with
 * "redefinition of typedef sis_ct_assert_101" - a -Wpedantic error
 * pointing at this line, with nothing wrong at it. __COUNTER__ is
 * unique across the translation unit. */
#define SIS_CT_ASSERT(cond) \
    typedef char SIS_CT_JOIN(sis_ct_assert_, __COUNTER__)[(cond) ? 1 : -1]


/* ATARI'S LAYOUT IS A BOARD FACT, so these hold only on the board. A
 * record overlays memory at a real address on the 68010, where a
 * pointer is four bytes and a cursor field has Atari's width exactly. A
 * host test compiles the same struct with eight-byte pointers, so its
 * offsets are its own and asserting Atari's would say nothing about the
 * image. What the host still checks is the ENTRY COUNT of a table,
 * which is the same number everywhere.
 *
 * THE TEST IS THE POINTER'S WIDTH AND NOT THE TARGET. make lint-tidy
 * lints the board's arm by defining __m68k__ while compiling for the
 * host, so a guard on the macro would hold where the pointers are still
 * eight bytes; src/mobrec.h already asks this question this way. */
#if __SIZEOF_POINTER__ == 4
#define SIS_LAYOUT_ASSERT(cond) SIS_CT_ASSERT(cond)
#else
#define SIS_LAYOUT_ASSERT(cond) SIS_CT_ASSERT(1)
#endif
/* A STRUCT'S WIDE FIELDS, IN THE ROM'S OWN BYTE ORDER.
 *
 * SIS_BE_STRUCT makes every scalar in a struct big-endian, so a plain
 * `rec->pos_x` reads the value the 68010 stored and `a = b` copies it,
 * with no accessor in the way. GCC emits the swaps on a little-endian
 * host and NONE on the cross build: measured, a long copy is one
 * `move.l` either way, identical to what rd_be32/wr_be32 compiled to.
 *
 * SIS_BE ON EVERY WIDE MEMBER IS NOT OPTIONAL, and the reason is
 * alignment, not order. A uint32_t aligns to 4 on x86 and to 2 on
 * m68k, so a long at an offset that is 2 mod 4 pads AWAY from the
 * ROM's layout on the host and the offsetof assert fires. `packed,
 * aligned(2)` pins it to 2 on both, which is what the 68010 requires
 * anyway. Measured: it costs NOTHING, a single `move.l` on m68k,
 * where whole-struct `packed` costs 31 instructions for one copy.
 *
 * This is also why a nested struct needs it: an inner struct at an
 * offset that is 2 mod 4 moves unless its own alignment is 2.
 *
 * Clang ignores scalar_storage_order and says so; the gate's
 * clang-tidy does not enable clang-diagnostic-*, and .clangd
 * suppresses unknown-attributes, so neither reports it. Nothing but
 * GCC compiles this tree. */
/* The `aligned(2)` half is NOT optional and has nothing to do with byte
 * order: without it a wide member pads to its natural alignment and the
 * offset asserts fire. Packing the WHOLE struct instead costs 31
 * instructions where a packed member costs 4, measured on m68k with
 * this project's flags. docs/codegen-measurements.md has the table. */
#define SIS_BE_STRUCT __attribute__((scalar_storage_order("big-endian")))
#define SIS_BE __attribute__((packed, aligned(2)))

/* A 16.16 FIXED-POINT VALUE, viewed the way the 68010 reads it: one
 * long for arithmetic, two words when only the whole part is wanted.
 * `v.w.whole` is a move.w of the first word and `a = b` a single
 * move.l, both measured.
 *
 * HERE RATHER THAN WITH A RECORD because it is not a record's field,
 * it is how this CPU holds a fraction: the velocity, position and
 * height fields all take this shape, and so does $1CC62's answer,
 * which belongs to no record at all.
 *
 * THE ORDER GOES ON BOTH LEVELS. Without it on the inner struct GCC
 * warns "type punning toggles scalar storage order" and `w.whole`
 * reads the two bytes back to front: tested, $03206481 came out as
 * 8195 rather than 800. */
union sis_fixed {
    uint32_t all SIS_BE;
    struct {
        int16_t whole;      /* the whole part */
        uint16_t frac;      /* the fraction below it */
    } SIS_BE_STRUCT w;
} SIS_BE_STRUCT;

/* One entry of a record's screen-position history: a column and a row,
 * packed into a long. $1B9CC writes it as a long and reads it back as a
 * long to compare, and $12824 reads the row half on its own as a signed
 * word, so both the whole and the halves are live.
 *
 * HERE AND NOT IN players.h, WHICH IS WHERE IT WAS. An actor record
 * carries one at +$28 as well, and players.h INCLUDES mobrec.h, so it
 * cannot be the file that declares a type mobrec.h needs. It belongs
 * beside union sis_fixed in any case: both are packed pairs of Atari's
 * and neither is the player's. */
union sis_screenpos {
    uint32_t all SIS_BE;
    struct {
        int16_t col;        /* the high word: the isometric column */
        int16_t row;        /* the low word: the display row */
    } SIS_BE_STRUCT w;
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(union sis_screenpos) == 4);
SIS_CT_ASSERT(offsetof(union sis_screenpos, w.row) == 2);

#endif /* SISYPHUS_ROMABI_H */
