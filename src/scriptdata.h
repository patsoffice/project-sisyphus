/* The drive-record script language: instructions and shapes.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT IS COMMITTED HERE AND WHAT IS NOT. This header is the language
 * $12896 interprets, written from reading sis_script: nineteen
 * instructions and the thirteen control-flow shapes the scripts are
 * built from. The scripts' own contents - where each object stands,
 * how long it waits, which frame list it animates - are level data,
 * generated into atari-assets/ by tools/scriptgen.py and not tracked.
 * README.md's reimplementation policy draws that line; see
 * docs/script-format.md for why the measurements put it here.
 *
 * A SHAPE IS A CONTROL-FLOW SKELETON, not a behavior claim. Naming one
 * for what it looks like it does is how a porter's guess ends up
 * structural, so these are named for the opcodes they contain. The one
 * liberty taken is `CYCLE`, which is justified by the
 * interpreter rather than by appearance: opcode 4 stores a count and
 * opcode 5 reads it, and `if (loop_a == 0) script_pc = loop_a_top`
 * makes a count of zero loop forever. Every script using a CYCLE shape
 * carries a zero there, so the tail does not fall through.
 *
 * EVERY MACRO EXPANDS TO A COMMA-SEPARATED WORD LIST, so that one
 * instruction is one line of an initializer and the emitted bytes are
 * the ROM's bytes. That is checked, not assumed: `make check-scriptdata`
 * compiles the generated stream for m68k and compares all 2740 bytes
 * against the staged image. A macro that drops or widens an operand
 * fails there.
 */
#ifndef SIS_SCRIPTDATA_H
#define SIS_SCRIPTDATA_H

#include <stddef.h>
#include <stdint.h>

/* SIS_BE_STRUCT and SIS_CT_ASSERT. struct sis_frame, which the FRAMES
 * operands point at, is declared at the foot of this file now rather
 * than in records.h. */
#include "romabi.h"

/* ---- the instruction set ----------------------------------------
 *
 * Operand widths come from sis_script's own fetches: `scr_word` takes
 * a whole word, `scr_lowbyte` takes the low byte of one and ignores
 * the high byte, and `scr_u32` takes a long across two words. A
 * lowbyte operand is still a word in the stream, which is why the
 * macros below write one.
 */

/* Opcode $00, five words, or nine when flag1e is 1. x, y and z are
 * signed: the port shifts them left by 19, 19 and 16 into pos_x,
 * pos_y and ground. flag and flavor are low bytes. flag1e reaches 2
 * in the shipped data and only 1 takes the long form, so the two
 * macros are separate rather than variadic. */
#define SCR_SPAWN(x, y, z, flag, flavor)                              \
    0x0000, (uint16_t)(int16_t)(x), (uint16_t)(int16_t)(y),           \
        (uint16_t)(int16_t)(z), (uint16_t)(flag), (uint16_t)(flavor)

/* The flag1e == 1 form: two words opcode 0 plants at +$26 and +$28,
 * then a long into head and frame_cur. */
#define SCR_SPAWN_PUB(x, y, z, flag, flavor, w26, w28, head)          \
    SCR_SPAWN(x, y, z, flag, flavor), (uint16_t)(w26),                \
        (uint16_t)(w28), SCR_LONG(head)

/* A long operand, high word first, as the 68010 stores it. */
#define SCR_LONG(a)                                                   \
    (uint16_t)(((uint32_t)(a) >> 16) & 0xFFFFu),                      \
        (uint16_t)((uint32_t)(a) & 0xFFFFu)

/* $01/$02: countdown word then a limit low byte; mode 1 reloads the
 * frame cursor from head_alt, mode 2 from head. */
#define SCR_ANIM_ALT(countdown, limit)                                \
    0x0001, (uint16_t)(countdown), (uint16_t)(limit)
#define SCR_ANIM(countdown, limit)                                    \
    0x0002, (uint16_t)(countdown), (uint16_t)(limit)

/* $03: a countdown word, and mode 0. */
#define SCR_WAIT(countdown) 0x0003, (uint16_t)(countdown)

/* $04/$05 and $06/$07: two independent counted loops. The opening
 * opcode stores the count and records the back edge; the closing one
 * decrements and branches. A count of zero loops forever. $04 counts
 * in loop_a, $06 in tick, which is also a pen index for flavor 6. */
#define SCR_LOOP_A(count) 0x0004, (uint16_t)(count)
#define SCR_NEXT_A() 0x0005
#define SCR_LOOP_B(count) 0x0006, (uint16_t)(count)
#define SCR_NEXT_B() 0x0007

/* $08: a guard word, then a long target taken when a player record is
 * within three units in both axes. The target is a script address. */
#define SCR_IF_NEAR(guard, target) 0x0008, (uint16_t)(guard), SCR_LONG(target)

/* $09/$0A/$0B: jump, call and return. $0A saves the word after its
 * operand; $0B restores it. Nothing in the shipped data calls, and the
 * two returns pair with opcode $11, which saves its own address. */
#define SCR_JUMP(target) 0x0009, SCR_LONG(target)
#define SCR_CALL(target) 0x000A, SCR_LONG(target)
#define SCR_RET() 0x000B

/* $0C/$0D: load a frame list. Both set frame_cur; $0C also sets head
 * and $0D head_alt, which is the list opcode 2 and opcode 1 reload
 * from. The operand points at an array of `struct sis_frame *` ended
 * by -1, which is NOT decomposed: it stays a ROM address. */
#define SCR_FRAMES(list) 0x000C, SCR_LONG(list)
#define SCR_FRAMES_ALT(list) 0x000D, SCR_LONG(list)

/* $0E: two signed words into vel_x and vel_y, each shifted left by 8.
 * $10 adds the velocity to the position once. */
#define SCR_VEL(vx, vy)                                               \
    0x000E, (uint16_t)(int16_t)(vx), (uint16_t)(int16_t)(vy)
#define SCR_MOVE() 0x0010

/* $0F: retire the record, through sis_recctl sub-op 1. */
#define SCR_KILL() 0x000F

/* $11: save this opcode's OWN address and drop to mode 4, so whatever
 * resumes the record re-executes it. The operand is a low byte into
 * region. */
#define SCR_SLEEP(attr) 0x0011, (uint16_t)(attr)

/* $12: a guard word, then a long target taken when no live player
 * record shares this record's region. */
#define SCR_IF_ALONE(guard, target)                                   \
    0x0012, (uint16_t)(guard), SCR_LONG(target)

/* ---- the shapes -------------------------------------------------
 *
 * Fourteen sequences cover all 81 scripts, and the six with more than
 * one user cover 73. The arguments are every operand of every
 * instruction, in order, so a shape is the skeleton and the generated
 * call supplies the content. The other eight sequences have one user
 * each and get no macro: a shape used once is not a shared skeleton,
 * and naming it would claim a pattern the data does not show.
 *
 * Two scripts are absent from this list on purpose. $1D70E and $1DE9E
 * each contain a jump whose target lies inside the stream, and the
 * stream is cut into struct members at exactly those longs so they can
 * relocate - so those two scripts' words land in more than one member
 * and cannot come from a single macro. The generated file emits them
 * instruction by instruction. docs/script-format.md has the diagram.
 */

/* THE COMMONEST SHAPE BY FAR, and it takes the LONG spawn: 38 scripts
 * are "publish an object here, then wait". A short SPAWN and a long one
 * are different instructions with different operand counts, so they
 * cannot share a shape - conflating them is how the first draft of this
 * header passed nine arguments to a six-argument macro. */
#define SCR_SHAPE_SPAWN_PUB_WAIT(x, y, z, f, fl, w26, w28, head, w)    \
    SCR_SPAWN_PUB(x, y, z, f, fl, w26, w28, head), SCR_WAIT(w)

#define SCR_SHAPE_SPAWN_FRAMES_ANIM(x, y, z, f, fl, l, cd, lim)       \
    SCR_SPAWN(x, y, z, f, fl), SCR_FRAMES(l), SCR_ANIM(cd, lim)

#define SCR_SHAPE_SPAWN_WAIT_FRAMES_ANIM(x, y, z, f, fl, w, l, cd, lim) \
    SCR_SPAWN(x, y, z, f, fl), SCR_WAIT(w), SCR_FRAMES(l),            \
        SCR_ANIM(cd, lim)

#define SCR_SHAPE_SPAWN_FRAMES_SLEEP(x, y, z, f, fl, l, a)            \
    SCR_SPAWN(x, y, z, f, fl), SCR_FRAMES(l), SCR_SLEEP(a)

/* SPAWN FRAMES SLEEP, then a forever CYCLE of frames/anim/frames/wait. */
#define SCR_SHAPE_SPAWN_SLEEP_CYCLE(x, y, z, f, fl, l0, a, n,         \
                                    l1, cd, lim, l2, w)               \
    SCR_SPAWN(x, y, z, f, fl), SCR_FRAMES(l0), SCR_SLEEP(a),          \
        SCR_LOOP_A(n), SCR_FRAMES(l1), SCR_ANIM(cd, lim),             \
        SCR_FRAMES(l2), SCR_WAIT(w), SCR_NEXT_A()

/* The same with one WAIT before the cycle opens. */
#define SCR_SHAPE_SPAWN_SLEEP_WAIT_CYCLE(x, y, z, f, fl, l0, a, w0, n, \
                                         l1, cd, lim, l2, w1)         \
    SCR_SPAWN(x, y, z, f, fl), SCR_FRAMES(l0), SCR_SLEEP(a),          \
        SCR_WAIT(w0), SCR_LOOP_A(n), SCR_FRAMES(l1),                  \
        SCR_ANIM(cd, lim), SCR_FRAMES(l2), SCR_WAIT(w1), SCR_NEXT_A()

/* ---- the stream -------------------------------------------------
 *
 * One object, cut into word runs at the three longs that point back
 * into it. `packed` keeps the pointers at their exact offsets: two of
 * the three sit 2 mod 4, and any padding would move every byte after
 * them.
 *
 * NO SIS_BE_STRUCT, AND THAT IS NOT AN OVERSIGHT. Every record in
 * records.h carries it because those structs are OVERLAYS: they are
 * laid over bytes a ROM image already holds, so the storage order has
 * to be the ROM's whichever machine reads them. This object is not an
 * overlay. It is our own data, emitted by our own compiler, and the
 * only build whose bytes have to match Atari's is the m68k one, where
 * big-endian IS the native order and the attribute would do nothing.
 *
 * Putting it on anyway does not merely waste a line, it breaks the
 * host build outright: GCC rejects `&sis_scripts.s1[0]` with "cannot
 * take address of scalar with reverse storage order", because a
 * pointer into a byte-swapped struct has no coherent meaning. The
 * three internal jumps ARE such pointers, so the attribute and the
 * whole point of decomposing the data cannot both be had.
 *
 * What keeps the board honest is `make check-scriptdata`, which
 * compares every emitted byte against the image.
 *
 * The pointers are `const uint16_t *` because that is what they point
 * at - an opcode word. On m68k each is four big-endian bytes, which is
 * what the ROM holds, and the linker relocates it to wherever the
 * stream lands. On host it is eight bytes and the struct is a
 * different shape, which is the point: a host test dereferences the
 * member instead of reading an offset out of a byte image.
 */
struct __attribute__((packed)) sis_script_stream {
    uint16_t s0[438];        /* +0     .. +875  */
    const uint16_t *t0;      /* +876   into s1  */
    uint16_t s1[33];         /* +880   .. +945  */
    const uint16_t *t1;      /* +946   into s2  */
    uint16_t s2[892];        /* +950   .. +2733 */
    const uint16_t *t2;      /* +2734  into s2  */
    uint16_t s3[1];          /* +2738  .. +2739 */
};

/* THE OFFSETS ARE ASSERTED IN POINTER WIDTHS, NOT IN BYTES, because
 * only the m68k build has 2740 bytes here: a host pointer is eight, so
 * every member after t0 slides and the struct is 2752. Writing `== 876`
 * asserted the board's layout and broke the host build, which is the
 * mistake this spelling exists to stop repeating.
 *
 * What both targets DO share is that there is no padding, and that is
 * the property byte-exactness needs - a pad byte before a 2-mod-4
 * pointer would move every byte after it. So each offset is the words
 * before it plus the pointers before it, and the size is the whole word
 * count plus three pointers. The board's actual 2740 bytes are proved
 * where that belongs: `make check-scriptdata` compiles this for m68k
 * and compares every byte against the staged ROM. */
#define SIS_SCRIPT_P sizeof(const uint16_t *)

SIS_CT_ASSERT(offsetof(struct sis_script_stream, t0) == 876);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s1) == 876 + SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, t1) == 942 + SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s2)
              == 942 + 2 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, t2)
              == 2726 + 2 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s3)
              == 2726 + 3 * SIS_SCRIPT_P);
SIS_CT_ASSERT(sizeof(struct sis_script_stream) == 2728 + 3 * SIS_SCRIPT_P);

extern const struct sis_script_stream sis_scripts;

/* ---- the spawn tables -------------------------------------------
 *
 * SIX BYTES, AND THE ONLY SPAWNER WHOSE ENTRIES ARE: two span bytes
 * and a script pointer, with no attr byte. The other four spawners use
 * struct sis_spawn_entry, which is eight. sis_transplant walks one of
 * these per level until a -1 in `lo`.
 *
 * A NULL `script` TAKES THE RANDOM ARM, where the LFSR picks one of the
 * four sub-tables and all four of its scripts are planted at once - so
 * one entry arms four. Exactly one entry in the shipped data is null,
 * on level 4.
 *
 * These tables are LEVEL DATA and are generated, not committed: a new
 * level is a new table over the same stream. The format is ours, so it
 * lives here; the contents are Atari's, so they do not.
 */
/* No SIS_BE_STRUCT, for the reason given at the stream above. The one
 * place an entry IS laid over ROM bytes is rom3_12dae, which runs only
 * on the cartridge, where native order already is the ROM's. */
struct __attribute__((packed)) sis_script_entry {
    uint8_t lo;                 /* +$0  trigger span, -> span_lo */
    uint8_t hi;                 /* +$1  trigger span, -> span_hi */
    const uint16_t *script;     /* +$2  -> script_src, or NULL */
};

/* Six bytes on the board, ten on the host: the span bytes plus one
 * pointer, with nothing padding the pointer up to an even multiple.
 * Asserted in pointer widths for the reason given at the stream. */
SIS_CT_ASSERT(offsetof(struct sis_script_entry, script) == 2);
SIS_CT_ASSERT(sizeof(struct sis_script_entry) == 2 + SIS_SCRIPT_P);

/* The terminator: sis_transplant stops on a negative `lo`. */
#define SIS_SCRIPT_END 0xFF

#define SIS_SCRIPT_LEVELS 6
#define SIS_SCRIPT_SUBTABS 4
#define SIS_SCRIPT_SUBTAB_LEN 4

/* One list per level, and the four sub-tables the null entry draws
 * from. Both are generated; see tools/scriptgen.py.
 *
 * INDEXED, NOT OFFSET. $12E0E computes `level * 4` and reads a long,
 * which is what a compiler emits for `levels[level]` over an array of
 * pointers: the six longs at $1DEC0 ARE that array. The multiply was
 * never in Atari's source and is not in ours.
 */
extern const struct sis_script_entry *const
    sis_script_levels[SIS_SCRIPT_LEVELS];
extern const uint16_t *const
    sis_script_subtabs[SIS_SCRIPT_SUBTABS][SIS_SCRIPT_SUBTAB_LEN];

/* THE SIX LISTS THEMSELVES, declared so that something names them. They
 * were static in the generated file and reached only through
 * sis_script_levels, which is fine for the code and wrong for the map:
 * tools/extents.py decides a cell is recovered by matching its name
 * against the extern declarations in src/, so six arrays that nothing
 * declared left six cells looking unconverted and kept 432 bytes of
 * them in the extent.
 *
 * THE COUNTS ARE ATARI'S. Each list is its spawn points and the $FF
 * entry that ends them, and the asserts below tie that count back to
 * the cell length: the ROM entry is six bytes, two for the row pair and
 * four for the script pointer, which is what struct sis_script_entry is
 * packed to on the board. The host's pointer is wider, so the assert
 * divides the cell by the ROM's six rather than comparing sizeof with
 * it. */
#define SIS_SCRIPT_ENTRY_ROM 6u
extern const struct sis_script_entry sis_script_level1[];
extern const struct sis_script_entry sis_script_level2[];
extern const struct sis_script_entry sis_script_level3[];
extern const struct sis_script_entry sis_script_level4[];
extern const struct sis_script_entry sis_script_level5[];
extern const struct sis_script_entry sis_script_level6[];

/* THE SIX ENTRY POINTS ONLY THE PORT NAMES. No table entry reaches
 * any of them, so following the tables cannot find them: region.c
 * plants four by flavor, proxwalk.c one at the goal and drive.c the
 * last through sis_plantrec. Every one was a bare cartridge address
 * in src/ until the stream became an object. $1D854 is 22 bytes
 * inside the script at $1D83E, on a SPAWN.
 *
 * TWO PAIRS FOR THE SAME TWO FLAVORS, both arms of the one script
 * rooted at $1D70E: the kill pair runs two frame lists and reaches
 * SCR_KILL, the other pair loops on IF_ALONE. A reader that assumes
 * one entry per flavor takes the wrong arm. */
extern const uint16_t *const sis_script_kill0b; /* $1D752, flavor $0B */
extern const uint16_t *const sis_script_scr0b;  /* $1D766, flavor $0B */
extern const uint16_t *const sis_script_kill0d; /* $1D798, flavor $0D */
extern const uint16_t *const sis_script_scr0d;  /* $1D7AC, flavor $0D */
extern const uint16_t *const sis_script_plant;  /* $1D854, sis_plantrec */
extern const uint16_t *const sis_script_goal;   /* $1DB80, the goal */

/* FROM src/records.h, which went to old-ports/. These two are ROM
 * data this file's readers walk, so they belong beside them rather
 * than in a shared tower of record types. */
/* ONE ANIMATION FRAME, $C bytes of ROM, reached through a script.
 *
 * A script is an array of longs, each either $FFFFFFFF or the address
 * of one of these, and a record's cursor walks it. $20C14, which the
 * four hammers on level 4 all carry, opens with the terminator and
 * then runs $21A6A, $21A8E and $21A9A three times over.
 *
 * THE BOX AT +$4 IS VERIFIED BY THE ARITHMETIC THAT READS IT, not by
 * its looks. The hammer frame at $21A6A holds `fc fc 08 08`, an
 * origin of (-4, -4) and a size of 8 by 8, and $29CCE's $0C arm turns
 * those four bytes into x in [-7, 7) and y in [-7, 7): the sprite's
 * own box grown by the marble's radius, measured in deltas from the
 * record to the marble. $175C8's acid walk reads the same four bytes
 * and substitutes (-2, -2) and 12 by 12 when the entry is the
 * terminator. All four are SIGNED, because both readers sign extend
 * them: widths come from the instructions, not from the fact that a
 * size is usually positive.
 *
 * +$0 THROUGH +$3 ARE NOT ESTABLISHED. They are two signed and two
 * small unsigned bytes ($21A6A has `fb fe 02 02`, $21386 `f0 fe 04
 * 04`) and no ported routine reads them, because the sprite drawing
 * is still Atari's. A name for them here would be a guess.
 *
 * +$8 IS A ROM ADDRESS and nothing more is claimed: $21A6A's is
 * $2993C. What lives there is not established either. */
/* struct sis_frame IS mobrec.h's, and used to be declared here too.
 * See the note above it there: the two disagreed on the extent and
 * named the same four bytes differently, and nothing included both
 * until $13966. */

/* ---- the spawn list, which is ROM data and not RAM ----
 *
 * FIVE ARRAYS ARE POPULATED THIS WAY, by near-identical routines
 * that index a per-level table with `$400394 * 4` and walk an
 * $FF-terminated list: the drive records, the Munchers, the marbles
 * here, the acid pools and the players. Only the drive records use a
 * 6-byte entry; the rest use this one. docs/record-format.md tables
 * the five. */
struct sis_acid_node;

struct sis_spawn_entry {
    uint8_t lo;              /* +$0  trigger span, -> +$76 */
    uint8_t hi;              /* +$1  trigger span, -> +$78 */
    /* +$2  the route, -> +$6E and +$72. A REAL POINTER: on the 68010 it
     * is the four big-endian bytes it always was, and NULL is the zero
     * that sends the entry down the random arm. */
    const struct sis_acid_node *def;
    uint8_t attr;            /* +$6  -> +$1B region */
    uint8_t pad;             /* +$7  always zero in every list */
};

/* NO RECORD IS DECLARED HERE FOR sis_olist, AND ONE WAS - WRONGLY.
 *
 * The 31 records at $4001DC on a $0E stride, the ones sis_idmap's
 * pointer table indexes, are struct sis_extent_head:
 * `{uint8_t type; uint8_t index; int16_t v[6];}` is exactly 14 bytes. A
 * `struct sis_olist_entry` went in here first with the same two bytes
 * and `unk_02[12]` where that type already names six words: strictly
 * worse, and a second name for one layout.
 *
 * SO THE RULE IS NOT JUST "A STRIDE IS A STRUCT". It is: a stride is a
 * struct, AND the struct may already exist. Search the strides and the
 * field pairs before declaring, which here would have meant noticing
 * that 1 + 1 + 12 is that shape.
 *
 * WHERE IT IS NOW, AND WHY THAT CHANGES THE ADVICE. This comment used
 * to place the type in src/extents.h and credit a cast in
 * src/display.c. Neither file exists: the ports moved, and the
 * declaration is old-ports/extents.h:49, which nothing in src/ includes
 * or uses. Its size assert lives there too and therefore NEVER RUNS,
 * old-ports being outside every build. So a routine substituted into
 * this area does not get to reuse the type; per AGENTS.md it writes it
 * again from the ROM, and the duplicate this comment warns about is a
 * duplicate of something that is not here. The warning still holds for
 * the records.h types, which are live and asserted. */

/* THE EXACT CONDITION, not __m68k__: TIDY_DEFS passes -D__m68k__ but
 * clang-tidy still parses with the host's 64-bit pointer, so the
 * narrower test is the one that is true on the board and false
 * everywhere else. `def` is a real pointer and these are the layout
 * the cartridge has. */
#if __SIZEOF_POINTER__ == 4
SIS_CT_ASSERT(offsetof(struct sis_spawn_entry, def) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_spawn_entry, attr) == 0x6);
SIS_CT_ASSERT(sizeof(struct sis_spawn_entry) == 0x8);
#endif

#endif /* SIS_SCRIPTDATA_H */
