/* Sisyphus record layouts: game state in work RAM, named.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * docs/record-format.md is the prose; this is the layout the compiler
 * can check. A record is a fixed-stride struct in work RAM holding one
 * animated thing's state, and this port has reached it as
 * `mem[slot + 0x18u]` throughout - six hundred of those across src/,
 * with the meanings living in struct comments and differential
 * headers. Two bugs this month were an offset read as the wrong
 * thing, so the offsets are worth a name.
 *
 * THE MEMBERS ARE BYTE ARRAYS ON PURPOSE, which is the whole design:
 *
 *   - NOTHING CAN READ A FIELD DIRECTLY. A record is big-endian in
 *     work RAM; the host tests build without SIS_NATIVE_MEMBUS and
 *     assemble each long byte by byte, so a `uint32_t pos_x` read
 *     through a cast would be right on the board and backwards in
 *     every host test - which is where the differentials run. Byte
 *     arrays make the accessors below the only way in.
 *   - `sizeof` CHECKS THE STRIDE. docs/record-format.md calls the
 *     stride the sanity check; declaring the members in order and
 *     asserting the total makes the compiler enforce it. A field put
 *     at the wrong offset, or a gap miscounted, breaks the build.
 *   - NOTHING IS EVER CAST to one of these. No pointer of this type is
 *     formed, so there is no strict-aliasing question and no
 *     -Wcast-align pragma of the kind sis_spawnrec used to carry.
 *
 * THE ACCESSORS KEEP `mem`, which is deliberate. The port reaches
 * records both ways - `mem[rec + n]` with a zero base on a board, and
 * SIS_AT elsewhere - and keeping the base in the signature makes a
 * migration a pure rename with NO change to the access path, which is
 * what lets a differential-pinned routine move safely. Dropping `mem`
 * is what a routine does when it enters ROM3; it is a separate step
 * from naming the field.
 *
 * SIS_ACTOR_AT IS STILL EXPORTED for the one read that cannot take a
 * `mem`: $1496E tests `+$18` BEFORE loading the context, so
 * sis_foetick spells it `at_b(slot + SIS_ACTOR_AT(h.status))` and must
 * keep doing so. That lazy read is worth 30 cycles and reverting it to
 * an accessor would quietly undo the $1706C-shaped fix.
 *
 * SCOPE IS WHAT ROM3 REACHES. Of the kinds docs/record-format.md
 * tabulates, only some are in the substituted image - foes, player
 * slots, HUD records, spawn records and cells - and the set grows as
 * routines land. A kind earns a struct here when it enters ROM3, not
 * before.
 */
#ifndef SISYPHUS_RECORDS_H
#define SISYPHUS_RECORDS_H

#include <stddef.h>
#include <stdint.h>

#include "membus.h"
/* FOR THE ARRAY BASES BELOW, and that is the whole reason. Each record
 * array's stride and count have always been spelled here, off the
 * struct, while its BASE sat in whichever .c file first needed it -
 * dchain.c had SIS_T789_ADDR and SIS_F0F_ADDR, slots.c grew a second
 * spelling of the first as SIS_T789_BASE, and dchain.h's own comment
 * already said the note lived "in records.h". Three names for two
 * addresses is exactly what a geometry macro is supposed to prevent. */
#include "memmap.h"

/* A compile-time assert that -std=c99 accepts: C11's _Static_assert is
 * not available and -Wpedantic would object to it as an extension. The
 * negative array size is the classic idiom; the counter below keeps
 * the typedef names distinct and nothing ever refers to them. */
#define SIS_CT_JOIN2(a, b) a##b
#define SIS_CT_JOIN(a, b) SIS_CT_JOIN2(a, b)
/* __COUNTER__ AND NOT __LINE__, and the difference is not cosmetic:
 * __LINE__ is unique within ONE file and these asserts live in two
 * headers that are included together. src/level.h's first three
 * landed on the same line numbers as three of records.h's and the
 * build failed with "redefinition of typedef sis_ct_assert_101" - a
 * -Wpedantic error pointing at this line, with nothing wrong at it.
 * __COUNTER__ is unique across the translation unit. */
#define SIS_CT_ASSERT(cond) \
    typedef char SIS_CT_JOIN(sis_ct_assert_, __COUNTER__)[(cond) ? 1 : -1]

/* A RECORD'S WIDE FIELDS, IN THE ROM'S OWN BYTE ORDER.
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
 * This is also why a nested record needs it: sis_clock sits at +$6A
 * of each animation record, which is 2 mod 4, so the inner struct's
 * own alignment has to be 2 or the outer one moves it.
 *
 * Clang ignores scalar_storage_order and says so; the gate's
 * clang-tidy does not enable clang-diagnostic-*, and .clangd
 * suppresses unknown-attributes, so neither reports it. Nothing but
 * GCC compiles this tree. */
#define SIS_BE_STRUCT __attribute__((scalar_storage_order("big-endian")))
#define SIS_BE __attribute__((packed, aligned(2)))

/* The wind rose's three axes, for sis_player_rec's rose[3][8]. */
enum { SIS_ROSE_X = 0, SIS_ROSE_Y = 1, SIS_ROSE_Z = 2 };

/* A 16.16 FIXED-POINT POSITION, viewed the way the 68010 reads it: one
 * long for arithmetic, two words when only the pixel coordinate is
 * wanted. `pos.w.whole` is a move.w of the first word and `a = b` a
 * single move.l, both measured.
 *
 * THE ORDER GOES ON BOTH LEVELS. Without it on the inner struct GCC
 * warns "type punning toggles scalar storage order" and `w.whole`
 * reads the two bytes back to front: tested, $03206481 came out as
 * 8195 rather than 800. */
union sis_fixed {
    uint32_t all SIS_BE;
    struct {
        int16_t whole;      /* the pixel coordinate */
        uint16_t frac;      /* the fraction below it */
    } SIS_BE_STRUCT w;
} SIS_BE_STRUCT;

/* ---- the sight triple: six bytes, and an ARRAY wherever it lands ----
 *
 * NOT A RECORD ARRAY of its own, and named here because three different
 * records hold a run of these and one RAM cell points into them.
 * phys.h describes $264AA as emitting "a triple - value, row, height"
 * through a cursor "it advances three words at a time", and three words
 * is this.
 *
 * WHERE THE RUNS ARE, from that same note: `kind` below 2 builds at
 * slot+$38 for five, at 2 at slot+$2C for five, and above 2 at rec+$26
 * for THREE - which is 18 bytes, and is exactly what closes type $0F's
 * $38 stride below.
 *
 * $40074E IS THE CURSOR, a pointer into whichever run is active, and
 * $400988 the parity bit beside it. BOTH ARE WRITTEN BY sis_sight NOW
 * and struct sis_sstate, which used to hold them as a caller's local,
 * is gone - see src/phys.h. The note here used to call that the cause
 * of $19E42's divergence; it was not, and src/rom3.c records what
 * replaced the diagnosis. Naming this triple was still the right first
 * half, because a cursor into an array of six-byte entries is what the
 * ROM keeps at $40074E. */
struct sis_sight_entry {
    uint16_t value SIS_BE;  /* +$0  the word $19E42's loop zeroes */
    uint16_t row SIS_BE;    /* +$2 */
    uint16_t height SIS_BE; /* +$4  sis_height's answer */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_sight_entry, row) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_sight_entry, height) == 0x4);
SIS_CT_ASSERT(sizeof(struct sis_sight_entry) == 0x6);

/* ---- THE SHARED PREFIX, +$00 through +$1B ----
 *
 * EVERY KIND STARTS WITH THIS, and $10392 is the citation: the arm
 * reset walks all six object arrays - $4019F8 on $38, $401890 on
 * $28, $401482 on $42, $401302 on $60, $4009A4 on $7C and $400A9C on
 * $56 - and writes the SAME TWO OFFSETS in each. A field that six
 * different strides agree on is shared by construction.
 *
 * SO IT IS A STRUCT OF ITS OWN, embedded by each kind rather than
 * repeated in each. A routine that works on any kind - $10392 does,
 * and so does anything that only asks "is this alive" - takes this
 * and does not care which array it is walking.
 *
 * IT STOPS AT +$1B, and $10392 is why that boundary is real rather
 * than convenient: its sixth loop clears +$1F as a byte, while type
 * 4 has a four-byte animation pointer at +$1C that would cover it.
 * So +$1C onward is NOT shared, whatever the kinds happen to put
 * there, and this struct does not reach into it. */
struct sis_rec_head {
    union sis_fixed vel_x;  /* +$00  folded into pos_x */
    union sis_fixed vel_y;  /* +$04 */
    union sis_fixed unk_08;
    union sis_fixed pos_x;  /* +$0C */
    union sis_fixed pos_y;  /* +$10 */
    union sis_fixed ground; /* +$14  the hop arc in the high word */
    uint8_t status;     /* +$18  ZERO IS DEAD; every tick tests it */
    /* +$19 IS THE INDEX WITHIN THIS RECORD'S OWN ARRAY, and $10392
     * is what assigns it: every one of its six loops stores the loop
     * counter here. Not a global object id - type 4's four carry 0
     * to 3 and type $0E's seven carry 0 to 6, read off the live
     * machine. It is the number a (type, index) handle resolves
     * through, and the number $15794 stores into an actor's +$56
     * when it picks a target. */
    uint8_t index;      /* +$19 */
    uint8_t mode;       /* +$1A  drives the dispatch */
    /* +$1B is COPIED FROM SPAWN ELEMENT BYTE 6, by $1B2xx for type 4
     * and from the same byte by the walker of $17230's records, so
     * it is a per-spawn attribute out of level data and not a type
     * the code assigns. It takes 0, 1, 4, 5 and 6 across the
     * readers, and the chase requires the actor's to EQUAL the
     * target's. What it selects is not established, so the name says
     * where it came from. */
    uint8_t spawn_attr; /* +$1B */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_rec_head, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_rec_head, ground) == 0x14);
SIS_CT_ASSERT(offsetof(struct sis_rec_head, status) == 0x18);
SIS_CT_ASSERT(offsetof(struct sis_rec_head, index) == 0x19);
SIS_CT_ASSERT(offsetof(struct sis_rec_head, spawn_attr) == 0x1B);
SIS_CT_ASSERT(sizeof(struct sis_rec_head) == 0x1C);

/* ---- the scroll history and the class byte, for the kinds $1B9CC
 * ---- is handed
 *
 * A SECOND SHARED SHAPE, NARROWER THAN sis_rec_head'S. $1B9CC packs
 * the display pair into one long and, when it matches neither of the
 * two entries above it, shifts the triple at +$1E down and stores the
 * new one at the head; before that it tests a class byte at +$58
 * against $2F, $30 and $31. Both offsets are outside the prefix, and
 * +$1C onward is NOT shared by all six kinds - $10392 settles that -
 * so this cannot be a rec_head.
 *
 * BUT IT IS SHARED BY THE KINDS THAT REACH IT, and the asserts below
 * are the proof rather than the claim: $15A12 hands it a marble
 * record and $121B8, $251DE, $2591A, $259B4 and $253EC hand it player
 * records, and both kinds already placed these three positions where
 * this struct puts them, named independently. sis_marble_rec calls
 * the triple clear_1E, clear_22 and unk_26; sis_player_rec names the
 * head long's two halves scr_x and scr_y, which is exactly the d4 and
 * d2 that $1BA6A packs - the high word is the display delta and the
 * low word the height fold.
 *
 * THE MIDDLE IS SKIPPED, NOT CLAIMED. `body` spans +$2A to +$57 and
 * the two kinds disagree all through it; naming it would be inventing
 * agreement. Nothing reads it through this type. */
struct sis_scroll_rec {
    struct sis_rec_head h;   /* +$00..+$1B */
    uint8_t unk_1C[2];
    uint8_t hist[3][4];      /* +$1E, +$22, +$26 */
    uint8_t body[0x2E];      /* +$2A..+$57, NOT shared - see above */
    uint8_t cls;             /* +$58 */
};

SIS_CT_ASSERT(offsetof(struct sis_scroll_rec, hist) == 0x1E);
SIS_CT_ASSERT(offsetof(struct sis_scroll_rec, cls) == 0x58);

#define SIS_REC_AT(f) ((uint32_t)offsetof(struct sis_rec_head, f))

/* ---- the drive record: 25 on a $56 stride at $400A9C ----
 *
 * The sixth array $10392 clears, and the one $13068 walks -
 * dchain.c steps `base9c + k * $56` twenty-five times. Every field
 * below is read off $13068 or its leaf $132E0.
 *
 * THE NAME IS THE PORT'S, NOT THE ROM'S. dchain.c calls this "the
 * drive loop" while tools/memmap.py calls the base sis_cells, which
 * is two names for one array and the same disagreement "foe" and
 * "acid" were. What these 25 records ARE is not established; the
 * struct describes the layout and claims nothing else.
 *
 * +$1F IS WHY $10392 TREATS THIS KIND SPECIALLY. Its sixth loop
 * clears +$0C, +$10 and +$1F where the other five clear only the
 * status and the index - and +$1F is the byte $13068 dispatches on,
 * `cmpi.b #0x3`, `#0x6` and `#0x19` against (0x1F,A2). The reset
 * clears a selector the driver reads. */
struct sis_drive_rec {
    struct sis_rec_head h;   /* +$00..+$1B */
    uint16_t countdown SIS_BE; /* +$1C  $13068 counts it down */
    uint8_t flag1e;          /* +$1E  tested against 1 at $132CA */
    uint8_t flavor;          /* +$1F  dispatched on: 3, 6, $19 */
    /* TWO COUNTER/LIMIT PAIRS OF THE SAME SHAPE, one per mode: bump
     * the counter while the limit is non-zero, act when they meet,
     * clear. Mode 1 uses the first, mode 2 the second. */
    uint8_t count_a;         /* +$20 */
    uint8_t limit_a;         /* +$21 */
    uint8_t count_b;         /* +$22 */
    uint8_t limit_b;         /* +$23 */
    /* THE VM'S TWO LOOP COUNTERS. $12896 is a bytecode interpreter,
     * and opcodes 4/5 and 6/7 are two independent counted loops of
     * identical shape: the opening op takes a count byte here and
     * saves the program counter as the back edge, the closing op
     * jumps back to it until the count runs out. A count of 0 loops
     * forever, which is the ROM's own `beq` before the decrement.
     *
     * +$25 IS GENUINELY TWO THINGS and neither name covers both, so
     * it keeps the one with a reader outside the VM. sis_pubreq
     * passes it to sis_emitpen as the pen index for flavor 6; opcode
     * 6 overwrites it with a loop count. The flavors do not overlap
     * in any script on hand, which is the only reason the reuse is
     * survivable, and nothing enforces that. */
    uint8_t loop_a;          /* +$24  opcode 4 loads, opcode 5 counts down */
    uint8_t tick;            /* +$25  counts to $1E, then sets $40075E;
                              *       ALSO opcode 6/7's loop count */
    uint16_t unk_26 SIS_BE;  /* +$26  opcode 0 plants it when flag1e is 1 */
    uint16_t unk_28 SIS_BE;  /* +$28  the other of that pair */
    sis_ptr loop_a_top SIS_BE; /* +$2A  opcode 4's back edge */
    sis_ptr loop_b_top SIS_BE; /* +$2E  opcode 6's back edge */
    /* THE SAVED PROGRAM COUNTER, written by two ops that both need to
     * come back somewhere: opcode $0A saves the word after the call
     * target and opcode $0B restores it, which is a call/return pair;
     * opcode $11 saves the address of its OWN opcode before dropping
     * into mode 4, so whatever resumes the record re-executes it. */
    sis_ptr ret_pc SIS_BE;   /* +$32  at an opcode word */
    /* NINE sis_ptr FIELDS, in two groups. loop_a_top, loop_b_top,
     * ret_pc, script_pc and script_src point at opcode words;
     * frame_cur, frame_pub, head and head_alt point at a
     * `struct sis_frame *`, so they are pointers to pointers and
     * reaching a frame is two loads. membus.h says why the type is a
     * long rather than a `uint16_t *` and a `struct sis_frame **`,
     * which is what Atari's own C must have written here. */

    /* THE BYTECODE PROGRAM COUNTER. Every one of $12896's 19 opcodes
     * advances this past the words it consumed, and the jump ops
     * ($08, $09, $0A, $0B, $12) assign it outright. It was called
     * `script`, which is what it POINTS INTO rather than what it is:
     * the script is the instruction stream, this is the cursor
     * walking it. sis_script's `scr_word` is the fetch-and-advance. */
    sis_ptr script_pc SIS_BE; /* +$36  at an opcode word */
    /* The script's start address, and its identity: sis_ptrmatch
     * compares this against a spawn entry's `def` to ask whether any
     * live record is already running that script. Unlike +$36 it does
     * not move. */
    sis_ptr script_src SIS_BE; /* +$3A  at the script's first word */
    /* TWO FRAME CURSORS, AND THEY ARE A DIFFERENT MACHINE from the
     * bytecode above. Each points at a long in an array of
     * `struct sis_frame *` terminated by -1, so reaching a frame is
     * always two loads: the cursor, then the long it names. $13344
     * spells that `movea.l` then `cmpi.l (a0)`, and sis_pubreq tests
     * the TARGET for the terminator, not the pointer.
     *
     * +$3E is the one the script moves: $132E0 advances it, and VM
     * opcodes 1, 2, $0C and $0D reload it from +$46 or +$4A. +$42 is
     * the one the DISPLAY reads: sis_pubreq copies +$3E into it on
     * every publish, and sis_dispbuild dereferences it twice to pick
     * the sprite for record types 3, 5 and 6. That is also why its
     * difference from +$46 is a frame index: $27F30's arm computes
     * `(+$42 - +$46) >> 2` over 4-byte pointers.
     *
     * +$42 read as unk_42 for as long as it did because its only
     * writers are a copy and a constant; the seven readers are all in
     * display.c, reached through a raw `rr + 0x42`. */
    sis_ptr frame_cur SIS_BE; /* +$3E  the script's cursor */
    sis_ptr frame_pub SIS_BE; /* +$42  the display's cursor */
    sis_ptr head SIS_BE;     /* +$46  one reload target at a -1 entry */
    sis_ptr head_alt SIS_BE; /* +$4A  the other; $13186 seeds $20C14 */
    /* THE PUBLISHED ORDER PAIR, and it is two words rather than the one
     * long it was written as. Both sides of it are accounted for:
     * sis_pubreq packs `hi << 16 | lo` in here, and sis_trail_step
     * takes the same long apart again as `dst >> 16` and `(int16_t)dst`
     * to get the screen point its particles run toward. A long that one
     * routine assembles from two words and another immediately splits
     * back into two words was never a long. The names match the pair
     * these same values land on in sis_dispblock.
     *
     * SIGNED, because both sides already treat them so: sis_pubreq
     * builds them in int16_t locals and sis_trail_step casts them back
     * to int16_t on the way out. Declaring them signed is what lets both
     * stop casting. */
    int16_t pub_x SIS_BE;    /* +$4E */
    int16_t pub_y SIS_BE;    /* +$50 */
    /* THE TRIGGER SPAN, which this record carries like every other
     * kind a per-level list plants: $12DFA copies the entry's two
     * bytes here and its sweep queries them to decide what the
     * marble has walked out of. They were inside unk_4E's eight
     * bytes, which splits 4 + 2 + 2 with nothing left over. */
    uint16_t span_lo SIS_BE; /* +$52 */
    uint16_t span_hi SIS_BE; /* +$54 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_drive_rec, countdown) == 0x1C);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, flavor) == 0x1F);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, count_a) == 0x20);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, count_b) == 0x22);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, limit_b) == 0x23);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, loop_a) == 0x24);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, tick) == 0x25);
/* The five fields above carved out of one unk_26[0x10], so each of
 * these pins a boundary inside what used to be opaque. Widening
 * unk_26 to a long, or dropping either of the two words, slides
 * everything below it and fires these rather than silently
 * repointing the VM's loop and return cells. */
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, unk_28) == 0x28);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, loop_a_top) == 0x2A);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, loop_b_top) == 0x2E);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, ret_pc) == 0x32);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, script_pc) == 0x36);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, script_src) == 0x3A);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, frame_cur) == 0x3E);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, frame_pub) == 0x42);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, head) == 0x46);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, head_alt) == 0x4A);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, span_lo) == 0x52);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, span_hi) == 0x54);
SIS_CT_ASSERT(sizeof(struct sis_drive_rec) == 0x56);

#define SIS_DRIVE_AT(f) ((uint32_t)offsetof(struct sis_drive_rec, f))
#define SIS_DRIVE_STRIDE ((uint32_t)sizeof(struct sis_drive_rec))
/* Twenty-five of them, which $10392's sixth loop and $12FD0's drive
 * loop both count to and neither derives. */
#define SIS_DRIVE_COUNT 25

/* ---- the marble record: two on a $7C stride at sis_marbrec ----
 *
 * TYPE 2, AND THE STEEL MARBLES. Settled 2026-12-17 by replaying a
 * full game: both records go live only on levels 2, 4 and 6, which
 * is exactly where their per-level spawn lists have entries, and
 * level 1's list is empty - the reason this array read dead for so
 * long. docs/record-format.md carries the measurement. The map cell
 * was already called sis_marbrec, which turns out to have been
 * right.
 *
 * EVERY FIELD HERE IS WRITTEN BY ONE ROUTINE, the spawner at $15A12
 * (sis_steelieplace), and that is where the citations point. It is the
 * best-attested record in this header for that reason: one writer,
 * read straight off the ROM.
 *
 * THE HEAD IS CONFIRMED FROM THE OTHER SIDE. The spawner writes the
 * spawn position to +$0C and +$10, which sis_rec_head already calls
 * pos_x and pos_y, and the list entry's attr byte to +$1B, which it
 * already calls spawn_attr. Neither name was chosen with this
 * routine in view. */
struct sis_marble_rec {
    struct sis_rec_head h;   /* +$00..+$1B */
    uint16_t unk_1C SIS_BE;
    uint32_t clear_1E SIS_BE; /* +$1E  $15B1E zeroes it */
    uint32_t clear_22 SIS_BE; /* +$22  $15B1A zeroes it */
    uint32_t unk_26 SIS_BE;
    /* A LONG, AND $1CD00 IS THE READER THAT FORCED THE SPLIT. Its
     * destroy arm takes |ground - this| and compares it against
     * $100000, so it is a height held in the same units as +$14
     * rather than a flag or a counter. What WRITES it is not
     * established, which is why the name says where it lives: the
     * split exists so the read is a field access instead of an
     * offset into unk_26. */
    union sis_fixed unk_2A;  /* +$2A  a height, in +$14's units */
    uint8_t unk_2E[8];
    uint8_t flag36;          /* +$36  $15B0E clears it */
    uint8_t unk_37;
    /* THE SIGHT RUN, and `trail[5][6]` is what this used to be called.
     * The old note had the evidence and the wrong conclusion: "$15B32
     * clears them with `mulu #6`. Only each slot's leading word is
     * cleared, not all six bytes" is $264F6's `clr.w (A0)` plus
     * `addq.l #6,A0` exactly, which is the sight builder's prologue.
     * $264D0 is `lea (0x38,A2),A0` - this field - so the FILLER names
     * it and the clear only described its shape. */
    struct sis_sight_entry sight[5];  /* +$38..+$55 */
    uint8_t flag56;          /* +$56  $15B26 clears it */
    /* COUNTED DOWN EVERY TICK, and +$56 chases it: $253EC's mode-1 arm
     * decrements this, then sends +$56 up while this one is at or above
     * it and down when it is below, tearing the mode down when +$56
     * reaches zero. The seeds are durations - $29CCE plants $3C for a
     * hammer squash, $20 for two other arms and $65 for its respawn
     * call - so the pair is an envelope over however many ticks this
     * holds. WHAT IT ANIMATES is not established. */
    uint8_t countdown;       /* +$57 */
    /* THE CLASS BYTE: WHAT KIND OF THING THIS MARBLE LAST TOUCHED.
     * $29CCE writes the drive record's flavor here from twenty-six of
     * its arms and puts the entry value back when no arm claimed the
     * walk, so it is the dispatcher's answer rather than a property of
     * the marble. $1706C's guard rejects a record whose class is $0A
     * and $160F6 reads it as well. The same byte is `cls` on the
     * player and scroll records, which the offsetof asserts near the
     * overlay pin together; this one was called flag58 until the
     * $29CCE walk was typed, which is why two of the three names
     * agreed and one did not. */
    uint8_t cls;             /* +$58  $15B2A clears it */
    /* SPLIT OUT OF A FOURTEEN-BYTE BLOB, for the reason +$2A was: a
     * read should be a field access and not an offset into unk_59.
     * $29CCE writes four of these and OUR CODE READS NONE OF THEM, so
     * every consumer is still in Atari's ROM and the three single bytes
     * keep position names on purpose. +$59 takes $0F, $12 and $FF
     * across fourteen write sites, which looks like a selector with $FF
     * for none, but nothing we have ported reads it to confirm that. */
    uint8_t unk_59;          /* +$59 */
    /* A SCRIPT POINTER, like the drive record's at +$36: $29CCE plants
     * $00020FAA here and slots.c plants the same long at the same
     * field, and $20FAA is a ROM address. */
    uint32_t script SIS_BE;  /* +$5A */
    uint8_t unk_5E;
    uint8_t unk_5F;          /* +$5F  $29CCE clears it before a squash */
    uint8_t unk_60;          /* +$60  $29CCE sets it to 2 there */
    uint8_t unk_61[6];
    uint8_t flag67;          /* +$67  $15B22 clears it */
    uint32_t unk_68 SIS_BE;
    uint16_t word6C SIS_BE;  /* +$6C  $15AFA writes $FFFF */
    /* THE NAVIGATION GRAPH, stored twice: a cursor that moves through
     * it and the fixed base it moves relative to. $15A74 writes the
     * same pointer to both. The blocks are lists of sis_spawn_node,
     * $FF-terminated.
     *
     * THE TWO WERE NAMED THE WRONG WAY ROUND until the records were
     * typed. $160AE advances +$6E and computes it FROM +$72
     * (`*(+$6E) = *(+$72) + step * 6`), $15C46 takes +$72 as the base
     * for every candidate address, and $15B72's identity compares read
     * +$72 - so +$6E is what moves and +$72 is what does not. The acid
     * record had the convention right all along, with def_cur the
     * LOWER of its pair at +$2C; this one had them inverted. */
    uint32_t def_cur SIS_BE; /* +$6E  the one navigation advances */
    uint32_t def_base SIS_BE; /* +$72  set once at spawn */
    /* THE TRIGGER SPAN, copied from the list entry's first two
     * bytes. $15B72 walks the live records asking whether a tile
     * falls inside it, so it is a query key, not a position. */
    uint16_t span_lo SIS_BE; /* +$76 */
    uint16_t span_hi SIS_BE; /* +$78 */
    /* AN INDEX INTO THE TYPE-1 EXTENT TABLE, and SIGNED: $15C52
     * sign-extends it and $15C54 shifts left two, so a negative value
     * reads BELOW $1EFF6 and the wrap is the 68000's own. $15C46
     * follows the long it selects to a record and takes that record's
     * +$0C and +$10 as the reference point for picking a waypoint, so
     * the name says which table it indexes rather than guessing at
     * what the selected record means. */
    int16_t ext_idx SIS_BE;  /* +$7A  SIGNED, see above */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_marble_rec, clear_1E) == 0x1E);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, clear_22) == 0x22);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, unk_2A) == 0x2A);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, flag36) == 0x36);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, sight) == 0x38);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, flag56) == 0x56);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, countdown) == 0x57);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, cls) == 0x58);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, unk_59) == 0x59);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, script) == 0x5A);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, unk_5F) == 0x5F);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, unk_60) == 0x60);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, flag67) == 0x67);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, word6C) == 0x6C);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, def_cur) == 0x6E);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, def_base) == 0x72);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, span_lo) == 0x76);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, span_hi) == 0x78);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, ext_idx) == 0x7A);
SIS_CT_ASSERT(sizeof(struct sis_marble_rec) == 0x7C);

#define SIS_MARBLE_AT(f) ((uint32_t)offsetof(struct sis_marble_rec, f))
#define SIS_MARBLE_STRIDE ((uint32_t)sizeof(struct sis_marble_rec))
/* Two of them, which $158CC hardcodes rather than reading the player
 * count - and which is also the most entries any level's spawn list
 * holds. The array is sized to the max number of this type that
 * can be live at once. */
#define SIS_MARBLE_COUNT 2

/* THE TYPE-2 POINTER TABLE, which $1599A loads as the immediate
 * #$1EFFE twice rather than taking as an argument. Its two longs are
 * ATARI ADDRESSES of the two steelie records, not host pointers, so a
 * reader casts each through SIS_AT.
 *
 * SIS_BE AND SIS_BE_STRUCT ARE BOTH REQUIRED, and a bare
 * `const uint32_t (*)[2]` was written here first and was wrong twice
 * over. $1EFFE is 2 mod 4, so a long there is WORD aligned: the 68010
 * reads it happily and portable C may not, which UBSan caught as "load
 * of misaligned address". And the bytes are big-endian, so a host read
 * through a plain uint32_t would byte-swap every entry silently once
 * the alignment was fixed. `packed, aligned(2)` and the big-endian
 * storage order are how every record in this file is already
 * declared. */
#define SIS_EXTAB_T2_ENTRIES (SIS_EXTAB_T2_LEN / 4)
struct sis_extab_t2_tab {
    uint32_t rec[SIS_EXTAB_T2_ENTRIES] SIS_BE;
} SIS_BE_STRUCT;
#define sis_extab_t2                                         \
    (*(const struct sis_extab_t2_tab *)(const void *)SIS_AT( \
        SIS_EXTAB_T2_ADDR))
/* NOT `4 * (LEN / 4) <= LEN`, which was written here first and is true
 * by construction of integer division: it restated the line above it
 * and could not fail. These two can. NAME THE EDIT THAT MAKES THEM
 * FAIL: shorten the cell in the map, or change the record count. */
SIS_CT_ASSERT(SIS_EXTAB_T2_LEN % sizeof(uint32_t) == 0);
SIS_CT_ASSERT(SIS_EXTAB_T2_ENTRIES == SIS_MARBLE_COUNT);

/* ---- the spawn list, which is ROM data and not RAM ----
 *
 * FIVE ARRAYS ARE POPULATED THIS WAY, by near-identical routines
 * that index a per-level table with `$400394 * 4` and walk an
 * $FF-terminated list: the drive records, the Munchers, the marbles
 * here, the acid pools and the players. Only the drive records use a
 * 6-byte entry; the rest use this one. docs/record-format.md tables
 * the five. */
struct sis_spawn_entry {
    uint8_t lo;              /* +$0  trigger span, -> +$76 */
    uint8_t hi;              /* +$1  trigger span, -> +$78 */
    uint8_t def[4];          /* +$2  the graph, -> +$6E and +$72 */
    uint8_t attr;            /* +$6  -> +$1B spawn_attr */
    uint8_t pad;             /* +$7  always zero in every list */
};

/* NO RECORD IS DECLARED HERE FOR sis_olist, AND ONE WAS - WRONGLY.
 *
 * The 31 records at $4001DC on a $0E stride, the ones sis_idmap's
 * pointer table indexes, ARE struct sis_extent_head in src/extents.h:
 * `{uint8_t type; uint8_t index; int16_t v[6];}` is exactly 14 bytes,
 * and src/display.c casts an idmap-resolved record straight to it. A
 * `struct sis_olist_entry` went in here first with the same two bytes
 * and `unk_02[12]` where the existing type already names six words -
 * strictly worse, and a second name for one layout.
 *
 * SO THE RULE IS NOT JUST "A STRIDE IS A STRUCT". It is: a stride is a
 * struct, AND the struct may already exist. Search the strides and the
 * field pairs before declaring, which here would have meant noticing
 * that 1 + 1 + 12 is the shape extents.h had all along. extents.h now
 * carries the size assert this nearly duplicated the type to get. */

SIS_CT_ASSERT(offsetof(struct sis_spawn_entry, def) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_spawn_entry, attr) == 0x6);
SIS_CT_ASSERT(sizeof(struct sis_spawn_entry) == 0x8);

#define SIS_SPAWN_AT(f) ((uint32_t)offsetof(struct sis_spawn_entry, f))
#define SIS_SPAWN_STRIDE ((uint32_t)sizeof(struct sis_spawn_entry))

/* THE sis_olist RECORD, which is worth saying here because it was
 * nearly declared a second time under another name. The 31 records at
 * $4001DC that sis_idmap's pointer table indexes are these: 1 + 1 + 12
 * is exactly the $0E stride the live table shows ($4001DC, $4001EA,
 * $4001F8, ...), and the display port resolved a queue byte through the
 * map and cast the result to this type. $18F46 compares the first two
 * bytes as a (type, index) handle and nothing else.
 *
 * It lived in extents.h until that header moved to old-ports/, with a
 * hand-rolled negative-array assert rather than SIS_CT_ASSERT because
 * extents.h did not include this file. Sitting here, that objection is
 * gone and it uses the same assert as every other record. THE STRIDE IS
 * THE POINT: a wrong size puts every sis_olist walk on the wrong record
 * and nothing else checks the number. */
struct sis_extent_head {
    uint8_t type;
    uint8_t index;
    int16_t v[6] SIS_BE;
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_extent_head, v) == 0x2);
SIS_CT_ASSERT(sizeof(struct sis_extent_head) == 0x0E);

/* A NODE OF THE GRAPH types 2 AND 4 point at: a tile and FOUR exits
 * back into the same list, $FF-terminated. Node 0 is where the
 * object appears - $15AAC turns its x and y into a position with
 * `<< $13` plus $40000, which centres it in the cell - and the rest
 * is the network it then roams.
 *
 * NOT EVERY SPAWNER'S NODE. The acid pools point at a FOUR-byte
 * entry instead; see struct sis_acid_node below. A spawn entry's
 * `def` says which format by which routine read it, so neither type
 * can be inferred from the entry alone. */
struct sis_spawn_node {
    uint8_t x;               /* +$0 */
    uint8_t y;               /* +$1 */
    uint8_t exit[4];         /* +$2 */
};

SIS_CT_ASSERT(sizeof(struct sis_spawn_node) == 0x6);

#define SIS_NODE_AT(f) ((uint32_t)offsetof(struct sis_spawn_node, f))
#define SIS_NODE_STRIDE ((uint32_t)sizeof(struct sis_spawn_node))

/* ---- the acid pool: seven on a $42 stride at $401482 ----
 *
 * TYPE $0E, the moving acid pools, which $17346 plants and
 * sis_acidmove walks. They appear on LEVELS 3 AND 6 ONLY, which is
 * why attract never shows one and no A/B row can witness a plant -
 * docs/record-format.md carries that and the differential covers
 * the path instead.
 *
 * SPAWNED IN WAVES. One list entry plants ONE pool when its attr is
 * $05 and SIX otherwise, and on level 3, where the entry's def is
 * zero, each pool's position is drawn from a pointer array by a
 * $13A98(2) COIN FLIP. So these records do not have fixed places.
 *
 * NO $40000 HERE. $15AAC and $14CDA centre a marble and a Muncher
 * in their cell by adding it after the shift; this one shifts and
 * stops, so a pool sits on the cell's corner.
 *
 * THE POSITION PICKS THE PICTURE, which is what makes this kind unlike
 * a Muncher. A pool's x and y choose which MOB images it shows, because
 * the pools FAKE TRANSPARENCY rather than being drawn through it. So
 * the two pairs below are coupled and not two independent mechanisms:
 * $1725A reaching the sequence terminator is what steps the position
 * AND calls sis_acidmove, so the picture and the place advance
 * together. (The rendering half is the project owner's account of the
 * game, not something read out of the ROM here.) */
struct sis_acid_rec {
    struct sis_rec_head h;  /* +$00..+$1B */
    uint8_t unk_1C[8];
    /* THE TICK PAIR, and it is the ACTOR RECORD'S at the same two
     * offsets: $1725A bumps the counter, compares it against the limit,
     * and on a match clears the counter and advances the sequence -
     * which is what sis_actor_rec's +$24 and +$25 do under these names.
     * Two kinds sharing a field pair is worth saying out loud; the
     * alternative is two names for one mechanism. */
    uint8_t counter;        /* +$24  bumped every tick */
    uint8_t limit;          /* +$25  the counter's limit, clamped to 1
                             * when it exceeds 2 */
    uint16_t unk_26 SIS_BE;
    uint32_t clear_28 SIS_BE; /* +$28  zeroed on a plant */
    /* THE MOVEMENT GRAPH, a fixed base and a cursor over FOUR-byte
     * nodes: sis_acidmove matches the node's tile against the record's
     * own and advances the cursor to base + node[2] * 4. NOT the pair
     * below - these two move the pool, those two animate it. */
    uint32_t def_cur SIS_BE; /* +$2C */
    uint32_t def_base SIS_BE; /* +$30 */
    uint16_t span_lo SIS_BE; /* +$34  the sweep's query key */
    uint16_t span_hi SIS_BE; /* +$36 */
    uint16_t unk_38 SIS_BE;
    /* THE ANIMATION SEQUENCE, which docs/record-format.md had already
     * placed and nothing had named: its "Where the kinds diverge" table
     * gives type $0E a sequence cursor at +$3A and a rewind target at
     * +$3E, against the actor record's +$58 and +$5C. $1725A is what
     * walks it - the cursor advances by FOUR and reloads from the head
     * on a $FFFFFFFF terminator, and reaching that terminator is what
     * triggers the position step and the sis_acidmove call. Same two
     * names the actor record uses for the same two jobs. */
    uint32_t seq_cur SIS_BE; /* +$3A */
    uint32_t seq_head SIS_BE; /* +$3E */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_acid_rec, counter) == 0x24);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, limit) == 0x25);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, clear_28) == 0x28);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, seq_cur) == 0x3A);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, seq_head) == 0x3E);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, def_cur) == 0x2C);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, def_base) == 0x30);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, span_lo) == 0x34);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, span_hi) == 0x36);
SIS_CT_ASSERT(sizeof(struct sis_acid_rec) == 0x42);

#define SIS_ACID_AT(f) ((uint32_t)offsetof(struct sis_acid_rec, f))
#define SIS_ACID_STRIDE ((uint32_t)sizeof(struct sis_acid_rec))
/* Seven, which is also the most entries any level's acid list holds
 * - level 3's one-plus-six wave fills the array exactly. */
#define SIS_ACID_COUNT 7

/* THE ACID POOL'S NODE, four bytes and not six. sis_acidmove reads
 * the tile at +$0 and +$1 and takes +$2 as an INDEX, advancing the
 * cursor to base + that * 4, which is what fixes the stride. The
 * level 6 blocks read `30 28 01 00 / 2f 27 02 00`, so +$3 is unused
 * padding and +$2 counts 1, 2, 3 up the list. */
struct sis_acid_node {
    uint8_t x;              /* +$0  node 0's is the spawn tile */
    uint8_t y;              /* +$1 */
    uint8_t next;           /* +$2  index, scaled by 4 */
    uint8_t pad;            /* +$3 */
};

SIS_CT_ASSERT(sizeof(struct sis_acid_node) == 0x4);

#define SIS_ACID_NODE_AT(f) ((uint32_t)offsetof(struct sis_acid_node, f))
#define SIS_ACID_NODE_STRIDE ((uint32_t)sizeof(struct sis_acid_node))

/* ---- the row records: 36 on a $10 stride at $401650 ----
 *
 * The array tools/memmap.py's sis_cells note calls "the $10 row records
 * at +$BB4" and ABUTS the one below: 36 times $10 is $240, so $401650
 * plus that is $401890 exactly, which is where types 7, 8 and 9 begin.
 * Two chains corroborating each other, the way that note describes the
 * whole block.
 *
 * TYPE $29, which the code states rather than the layout: both spawn
 * calls in the walk pass $29 as the type - sis_unqueue(.., 0x29, id)
 * and sis_spawnrec(0x29, ..) - so these records' own type number is not
 * in the record, it is in the two call sites. That is why +$0 is an
 * `id` and not a `kind`: it is the index WITHIN the type, and the walk
 * compares it against $18 to pick which table resolves it.
 *
 * THE $1844A WALK RUNS ON LEVEL 4 ONLY, gated on the level word at
 * $400394 holding 3 and on an arm byte at $400760. Like the type 7/8/9
 * walk, attract never enters it.
 *
 * +$0E IS NOT ITS OWN FIELD, and that is worth stating because the
 * caller reads it as one: $1844A takes the word at the record's +$0E to
 * pick a sound table, and that word is the LOW HALF of the `order` pack
 * at +$C. So the sound choice is made on the packed scroll low word -
 * the same `lo` sis_18972 just computed - not on a separate cell. */
/* A RESPAWN POINT. sis_respawntab holds one pointer per level and
 * each points at an array of these, terminated by a tile_x of $FF.
 * $262B2 walks one backwards from the terminator and $2637A walks the
 * same array forwards looking for the nearest match.
 *
 * READ OFF THE ROM: the level-0 list at $1F1D8 starts
 * `0a 16 00 00  16 0a 00 00  0c 1c 00 00`, which is the shape - two
 * tile coordinates, an attribute and a pad - and every entry in every
 * list follows it. The coordinates are TILE INDICES: both readers
 * compute `index * 8 + 4` to get the tile's centre in world units.
 *
 * THE ATTRIBUTE IS THE RECORD'S spawn_attr. $2591A copies this byte
 * to the respawning record's +$1B, which sis_rec_head already calls
 * spawn_attr, and $262B2 only accepts an entry whose attribute
 * matches the record's own +$1D less one.
 *
 * THE TWO READERS DO NOT COMPARE THE SAME THING, and the difference is
 * read off the instructions rather than assumed. $262B2 matches +$1D
 * LESS ONE, as above; $2637A loads +$1D and compares attr against it
 * DIRECTLY, with no adjustment - its loop is
 * `for (p = respawntab[level]; p[0] != $FF; p += 4) if (p[2] == rec[$1D])`,
 * and the entry it settles on has its attr stored to sis_respawn_attr
 * along with `index * 8 + 4` into sis_respawn_x and sis_respawn_y. Do
 * not "fix" one of the two into agreement with the other.
 *
 * That reading was recovered from a DUPLICATE struct, now deleted: a
 * second four-byte description of this same table lived in level.h as
 * sis_spawn_point, calling this byte `cls` for $2637A's same-class
 * test. It had no users, so it went, but it was right about the byte
 * and this comment did not have that part. */
struct sis_respawn_pt {
    uint8_t tile_x;         /* +$0  $FF terminates the array */
    uint8_t tile_y;         /* +$1 */
    uint8_t attr;           /* +$2  -> the record's spawn_attr */
    uint8_t pad;            /* +$3  zero in every entry read */
};

SIS_CT_ASSERT(sizeof(struct sis_respawn_pt) == 4);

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
struct sis_frame {
    uint8_t unk_0;          /* +$0  read signed by the ROM, unread here */
    uint8_t unk_1;          /* +$1 */
    uint8_t unk_2;          /* +$2 */
    uint8_t unk_3;          /* +$3 */
    int8_t box_x;           /* +$4  box origin, record-relative */
    int8_t box_y;           /* +$5 */
    int8_t box_w;           /* +$6  box size */
    int8_t box_h;           /* +$7 */
    uint8_t data[4];        /* +$8  a ROM address */
};

SIS_CT_ASSERT(offsetof(struct sis_frame, box_x) == 0x04);
SIS_CT_ASSERT(sizeof(struct sis_frame) == 0x0C);

/* A PLANE, and $1CD00 is the only reader. sis_planetab holds one
 * pointer per group and the groups are arrays of these on a $10
 * stride, walked until the terminator bit in the first word.
 *
 * THE FIRST WORD CARRIES TWO THINGS, which is why it is not just
 * `nx`. $1CD00 tests `word > 0x800` and, when set, subtracts $1000 to
 * recover the component and treats the entry as the LAST of its
 * group - so bit $800 is a terminator flag riding in the x component,
 * and the component itself is only 12 bits wide. The port keeps the
 * raw word and does that arithmetic where the ROM does.
 *
 * THE THREE COMPONENTS ARE WORDS AND THE REST ARE SIGNED BYTES: the
 * dot product multiplies the three words by (delta - origin) through
 * `muls.w`, and the six bounds and three origin offsets are read with
 * sign-extending byte loads. Widths come from the instructions, not
 * from guessing. */
struct sis_plane_rec {
    uint16_t nx;            /* +$00  x component, with bit $800 */
    uint16_t ny;            /* +$02 */
    uint16_t nz;            /* +$04 */
    uint8_t x_lo;           /* +$06  the three inclusive windows */
    uint8_t x_hi;           /* +$07 */
    uint8_t y_lo;           /* +$08 */
    uint8_t y_hi;           /* +$09 */
    uint8_t z_lo;           /* +$0A */
    uint8_t z_hi;           /* +$0B */
    uint8_t ox;             /* +$0C  the origin the deltas subtract */
    uint8_t oy;             /* +$0D */
    uint8_t oz;             /* +$0E */
    uint8_t unk_0F;
} __attribute__((scalar_storage_order("big-endian")));

SIS_CT_ASSERT(offsetof(struct sis_plane_rec, x_lo) == 0x06);
SIS_CT_ASSERT(offsetof(struct sis_plane_rec, ox) == 0x0C);
SIS_CT_ASSERT(sizeof(struct sis_plane_rec) == 0x10);

struct sis_row_rec {
    uint8_t id;             /* +$0  index within type $29, vs $18 */
    uint8_t pad_1;          /* +$1 */
    /* Counts down while positive; the walk writes $FFFF when it fires
     * and then treats $FFFF as "the sequence at +$8 is running". */
    uint16_t timer SIS_BE;  /* +$2 */
    uint8_t tile_x;         /* +$4  shifted left 3 for pixels */
    uint8_t tile_y;         /* +$5 */
    uint16_t height SIS_BE; /* +$6  added to sis_h97e for lo */
    uint32_t seq_cur SIS_BE; /* +$8  advanced a long at a time */
    /* hi<<16 | lo, the pack sis_18972 builds. Its low half at +$E is
     * what the caller reads back. */
    uint32_t order SIS_BE;  /* +$C */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_row_rec, timer) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_row_rec, tile_x) == 0x4);
SIS_CT_ASSERT(offsetof(struct sis_row_rec, height) == 0x6);
SIS_CT_ASSERT(offsetof(struct sis_row_rec, seq_cur) == 0x8);
SIS_CT_ASSERT(offsetof(struct sis_row_rec, order) == 0xC);
SIS_CT_ASSERT(sizeof(struct sis_row_rec) == 0x10);

#define SIS_ROW_AT(f) ((uint32_t)offsetof(struct sis_row_rec, f))
#define SIS_ROW_STRIDE ((uint32_t)sizeof(struct sis_row_rec))
/* Thirty-six, and the walk splits them in three twelves: the sound
 * group is `i < $0C ? 0 : (i < $18 ? 1 : 2)`. */
#define SIS_ROW_COUNT 36

/* ---- types 7, 8 and 9: nine on a $28 stride at $401890 ----
 *
 * The array docs/record-format.md's type table gives as "7, 8, 9"
 * sharing one base, and the one $1912C walks nine times.
 *
 * +$25 IS THE TYPE NUMBER HERE, AND ONLY HERE. The caution is worth
 * more than the fact, and type $0F's record below is why: that one's
 * planter writes 8 into the same offset while passing $0F to
 * sis_spawnrec as its type. So this is not a shared "type byte" at a
 * fixed offset across the record kinds - the acid record's +$25 is its
 * `limit` and the actor record's is too. What makes it the type in THIS
 * record is that its seeder writes 7, 8 or 9 and then hands that same
 * byte to sis_spawnrec; nothing about the offset says so.
 *
 * THE PORT ALREADY KNEW. sis_18ffa, the seeder, assigns it straight
 * from $18FFA: `k < 3 ? 7 : (k < 6 ? 8 : 9)`
 * - three of each at fixed slots, in index order. So the array being
 * shared means it is three arrays of three laid end to end and
 * partitioned by position, not a free list, and that was readable in
 * dchain.c before this struct existed. The open question in
 * record-format.md - "what distinguishes them" - was answerable from the
 * code the whole time.
 *
 * WHAT THE PLAYED GAME ADDED IS CONFIRMATION, not the fact: reading the
 * live array on level 5 shows all nine live at once with +$25 holding
 * 7,7,7,8,8,8,9,9,9 against index 0 to 8, which is the seeder's
 * assignment observed rather than inferred. It also fixes a trap - the
 * base is INSIDE sis_cells, so before a level seeds them these bytes
 * are cell-block paint and a dump taken in attract looks like nine live
 * records full of noise.
 *
 * WHAT THEY ARE IS A HYPOTHESIS AND IS LABELLED ONE. Patrick's reading
 * is that these are the small squashable creatures of level 5, one kind
 * per type - which fits what the array does without establishing it:
 * nine of them, three kinds of three, live only on that level, and in
 * the recording they come up together around frame 9400 and are all
 * dead by 11040, which is what being squashed one at a time would look
 * like. The struct is named for the type NUMBERS on purpose until
 * something settles it. See docs/record-format.md on "ghost" and "foe",
 * which are both porter inventions this project is still unpicking.
 *
 * THE VALUE HERE IS THAT $1912C's `!= 7` BECOMES A TYPE TEST rather
 * than a magic number. Types 8 and 9 move by advancing the sequence and
 * folding on its terminator; type 7 either advances (mode 2) or folds
 * every tick and turns every fourth. The sequences are per-kind too,
 * read off the live window: kind 7 runs in $21F72..$21F8A, kind 8 in
 * $2197E..$21A62 and kind 9 in $21DCE..$21F1A. */
struct sis_t789_rec {
    struct sis_rec_head h;  /* +$00 through +$1B */
    uint8_t seq_cur[4];     /* +$1C  advanced a long at a time */
    /* +$20 IS THE PUBLISH PACK, hi<<16 | lo - the same shape
     * sis_1778e writes at an acid record's +$28 and sis_textpos writes
     * at a HUD record's `order`. sis_199d6 is what fills it here. */
    uint8_t order[4];       /* +$20 */
    uint8_t counter;        /* +$24  bumped every tick, limit 1 or 3 */
    /* +$25 IS THE TYPE NUMBER: 7, 8 or 9, three records each. */
    uint8_t kind;           /* +$25 */
    /* +$26 IS THE FACING, and $19976 is the citation: it reads this
     * byte TWICE and uses it to index two word tables - sis_stepx at
     * $244B6 and sis_stepy at $244D6, both loaded as immediates - then
     * adds each entry shifted left 8 to pos_x and pos_y. So it selects
     * a direction, not a distance; the shift is what turns a table word
     * into a position delta. sis_facing is what sets it, and
     * sis_retry12 writes 4 into it when a charge fails. */
    uint8_t facing;         /* +$26 */
    uint8_t unk_27;
};

SIS_CT_ASSERT(offsetof(struct sis_t789_rec, seq_cur) == 0x1C);
SIS_CT_ASSERT(offsetof(struct sis_t789_rec, counter) == 0x24);
SIS_CT_ASSERT(offsetof(struct sis_t789_rec, kind) == 0x25);
SIS_CT_ASSERT(sizeof(struct sis_t789_rec) == 0x28);

#define SIS_T789_AT(f) ((uint32_t)offsetof(struct sis_t789_rec, f))
#define SIS_T789_STRIDE ((uint32_t)sizeof(struct sis_t789_rec))
/* Nine: three of each kind, and the walk's own `cmpi #9`. */
#define SIS_T789_COUNT 9
/* $10392's clear states the base, the stride and the count in one line
 * - `clear(0x401890u, 0x28u, 9)` - and $1926C loads the same long as an
 * immediate. Spelled off sis_cells because that is the region it lives
 * in, at +$DF4, the way $1B12A's row records are spelled. */
#define SIS_T789_ADDR (SIS_T789REC_ADDR)

/* ---- type $0F: ten on a $38 stride at $4019F8 ----
 *
 * THE LAST ARRAY IN docs/record-format.md's TYPE TABLE to get a struct.
 * $10392's clear states the geometry - `clear(0x4019F8u, 0x38u, 10)` -
 * and three ports reach it: $19A40 plants into it, $19BAA walks it, and
 * $19E42 publishes one record.
 *
 * EVERY FIELD IS WRITTEN BY THE PLANTER, which is what makes this one
 * cheap to be sure of. $19A40's plant sets, in order: +$04 to
 * $FFFC0000, +$0C and +$10 from the pair table shifted left 19 plus
 * $40000, +$14 to $3FD80000, +$18 to 1, +$1A to 1, +$1B to 0, +$1C to
 * $224CA, +$24 to 0 and +$25 to 8. The walk then tests +$18 for 1 and
 * reads +$0C as a tile by shifting right 3.
 *
 * THE TAIL IS $19E42's, and it fills the stride exactly: the pack lands
 * at +$20, and the three words it zeroes at +$26, +$2C and +$32 are the
 * first word of three SIX-byte entries, so $26 plus $12 is $38 with
 * nothing left over.
 *
 * IT IS sis_t789_rec's SHAPE ON A WIDER STRIDE - head, a sequence
 * cursor at +$1C, a counter at +$24 - which is the kind of near-match
 * worth saying out loud rather than folding: the two differ by this
 * one's +$20 pack and +$26 triple, and by $10 of stride. */
struct sis_f0f_rec {
    struct sis_rec_head h;  /* +$00 through +$1B */
    uint8_t seq_cur[4];     /* +$1C  planted as $224CA */
    /* The hi<<16|lo pack, as the row record's `order` is. $19E42
     * builds it through dchain_pkpack. */
    uint8_t order[4];       /* +$20 */
    uint8_t counter;        /* +$24  planted as 0 */
    /* +$25 IS THE LIMIT, not a type, and $19BAA's walk is what says so:
     * it bumps +$24 and tests `+$25 <= +$24`, then clears the counter -
     * the same counter/limit pair the actor and the acid records carry
     * at these two offsets, and it rewrites this byte to 1 or 4 as it
     * goes. The planter's 8 is an initial limit.
     *
     * WHICH MAKES sis_t789_rec's `kind` THE ODD ONE OUT, and that is
     * now the right way round: three of the four records that reach
     * +$24/+$25 use them as counter and limit, and types 7, 8 and 9 do
     * not - their walk takes its limit from the MODE (1 for mode 1, 3
     * otherwise) and reads +$25 as the type instead. */
    uint8_t limit;          /* +$25 */
    /* THE KIND-3 SIGHT RUN, and naming it is what closes the stride:
     * three six-byte triples is 18 bytes, $26 + $12 = $38 exactly. */
    struct sis_sight_entry sight[3];   /* +$26 */
};

SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, seq_cur) == 0x1C);
SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, order) == 0x20);
SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, counter) == 0x24);
SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, limit) == 0x25);
SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, sight) == 0x26);
SIS_CT_ASSERT(sizeof(struct sis_f0f_rec) == 0x38);

#define SIS_F0F_AT(f) ((uint32_t)offsetof(struct sis_f0f_rec, f))
#define SIS_F0F_STRIDE ((uint32_t)sizeof(struct sis_f0f_rec))
/* Ten, and $19A40's walk counts to it twice per pair. */
#define SIS_F0F_COUNT 10
/* $10392's clear states base, stride and count - `clear(0x4019F8u,
 * 0x38u, 10)` - and $19DA8 loads the same long as an immediate.
 * Spelled off sis_cells at +$F5C, as the two arrays below it are. */
#define SIS_F0F_ADDR (SIS_F0FREC_ADDR)

/* ---- $400666 to $4006A7: TWENTY-TWO GLOBALS, AND NO RECORD ----
 *
 * There is no struct here any more, and the reason is worth the
 * space because two were tried and both were wrong.
 *
 * THE ACCESS WIDTHS RECONSTRUCT ATARI'S DECLARATIONS. Reading each
 * variable's instructions back gives a plain run of globals: two
 * char reflect flags, a char support mask, four char direction
 * codes, eight short heights, three long save words, and eleven
 * more shorts for the query. Sixty-six bytes with every one
 * accounted for and no padding except what char alignment forces.
 *
 * THAT PADDING IS THE PROOF. The seven char variables sit at
 * $400666, $400668, $40066A, $40066C, $40066E, $400670 and
 * $400672 - stride 2, each with its odd byte unreferenced by any
 * instruction in the ROM and never written across 600 frames of a
 * recorded game. That is a compiler aligning seven separate char
 * globals. Members of a struct would have PACKED, at +$00 through
 * +$06, so a struct is the one layout the addresses rule out.
 *
 * NEITHER WERE THE HEIGHTS AN ARRAY. $1C676 normalizes all eight
 * at $1CA66 to $1CAAE as eight `sub.w` against eight absolute
 * addresses, reloading sis_norm into A5 before each one, and
 * $160F6 selects among them by a cascade on the support bit. An
 * array would be `sub.w D0,(A4)+` under a dbra and an indexed
 * read. The SIS_DISP_HEIGHT macro that stood here, and the `+ i *
 * 2` in test_slots.c, were ours: we wrote the walk and then read
 * it back as evidence.
 *
 * SO THE MAP NAMES EACH ONE, the way it already named
 * sis_bounce_x and sis_bounce_y, and every port reaches them
 * through SIS_<NAME>_ADDR with the width spelled at the access.
 * The two structs that stood here, sis_dispblock and its nested
 * sis_disp_pub, cost a wrong name on sis_pubrec's +$10 and
 * modeled sis_slope as a byte when the ROM writes it with
 * `move.w` - a high-byte read of a big-endian 1 is 0, so that
 * field could only ever have read false. */

/* ONE OF THE FOUR DIRECTION DESCRIPTORS, three words wide. The
 * comment on sis_player_rec's array had already read the shape out of
 * $1C014's last loop: an angle, then a screen pair. $1C014 writes word
 * 0 from SIS_ORITAB_ADDR and words 1 and 2 from the pair biased by
 * scr_x and scr_y, which is what these names are. */
struct sis_desc {
    uint16_t angle SIS_BE;  /* +$0  out of SIS_ORITAB_ADDR */
    uint16_t x SIS_BE;      /* +$2  screen pair, biased by scr_x */
    uint16_t y SIS_BE;      /* +$4  and by scr_y */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_desc, x) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_desc, y) == 0x4);
SIS_CT_ASSERT(sizeof(struct sis_desc) == 0x6);

/* ---- the player slot: two on a $E2 stride at $400018 ----
 *
 * TYPE 1, the largest kind. Only what has been READ is named; the
 * rest is unk so the members sum to the stride and `sizeof` can
 * check it.
 *
 * THE WINDROSE IS THE TILE'S TILT, held as eight direction vectors.
 * Three parallel arrays, not three unrelated tables: $25B40 seeds
 * +$74 from $1D3F4 and +$84 from $1D3FC, each byte sign extended
 * then shifted left eleven, and zeroes +$94. $1771E then takes one
 * entry from each as v0, v1, v2 and puts the triple through a 3x3
 * rotation - which is what says they are the X, Y and Z COMPONENTS
 * of the same eight vectors.
 *
 * THE ROTATION IS THE SURFACE ORIENTATION. It is built by
 * orient_tilt off the sine table at $1EDA2, and the seed leaves z
 * at ZERO - so the rose starts flat and the tilt is what lifts it
 * out of the horizontal. Each entry ends up a direction along the
 * surface the marble is standing on, which is what rolling a marble
 * on a slope needs.
 *
 * EIGHT DIRECTIONS FROM TWO BASIS VECTORS: $1771E derives entries 2
 * through 7 of each array from entries 0 and 1 as -a, -c, a+c, -c-a
 * and a-c. The seed supplies the first two and the compass follows.
 *
 * PER SLOT, NOT PER TILE, which is the part the name hides. It is
 * recomputed for whatever tile that marble is on - respawn.c seeds
 * it when a marble arrives somewhere new. */
struct sis_player_rec {
    struct sis_rec_head h;   /* +$00..+$1B */
    uint8_t unk_1C;
    /* THE GROUP THE RESPAWN SEARCH MATCHES ON, read signed: $2639A is
     * `move.b $1D(A2),-$1(A6)` and $262B2 reads the same byte, each
     * comparing it against a respawn point's attr byte. $262B2
     * DECREMENTS IT FIRST when it is non-zero, so the stored value is
     * one above the attr it selects. Nothing in the port writes it -
     * it arrives from code that is still Atari's - which is why the
     * name says what reads it rather than what sets it. */
    uint8_t respawn_group;   /* +$1D */
    /* WHERE THE SLOT IS ON SCREEN, signed, and two readers agree:
     * $1C014 biases each of its four descriptors by these two, and
     * sis_gate tests scr_y against -$10..$100, which is a ROW WINDOW
     * and not a world coordinate. They are not the anchored tile
     * below, which is in tile units. */
    uint16_t scr_x SIS_BE;   /* +$1E */
    uint16_t scr_y SIS_BE;   /* +$20 */
    /* TWO LONGS AND FOUR BYTES, not twelve loose bytes. $259B4 and the
     * respawn path both clear EXACTLY EIGHT of these twelve, as two
     * aligned longs:
     *
     *   $25AA4  move.l D0,(0x26,A2)
     *   $25AA8  move.l D0,(0x22,A2)
     *
     * and both leave +$2A..$2D alone. A compiler clearing a twelve-byte
     * array clears twelve bytes; clearing two aligned longs and
     * skipping the rest is two long FIELDS being assigned. Two
     * independent routines agree on the width, which is the evidence -
     * the byte-array spelling was a transcription of the stores.
     *
     * THE NAMES STAY `unk_`: the width is proven, the meaning is not.
     * What this buys is that both routines now assign them instead of
     * calling wr_be32 into an array, and a byte-order helper left in a
     * port is the marker for exactly this - a field the map has not
     * named yet. */
    uint32_t unk_22 SIS_BE;
    uint32_t unk_26 SIS_BE;
    uint8_t unk_2A[4];
    /* THE ANCHORED TILE: $160F6 stamps tile_x and tile_y here when
     * the slot settles, then compares the live tile against them to
     * decide whether it has moved off. */
    uint16_t anchor_x SIS_BE; /* +$2E */
    uint16_t anchor_y SIS_BE; /* +$30 */
    /* A SECOND TILE PAIR, AND THE RESPAWN SEARCH'S ORIGIN. $2637A
     * subtracts a respawn point's tile_x and tile_y from these two and
     * scales the gaps by 16 into its distance metric, so they are in
     * TILE UNITS like the anchor above and not the screen units at
     * +$1E. Which of the two the search should use is settled by the
     * instruction: $2637A reads $32 and $34, not $2E and $30.
     *
     * NOT THE SAME CELL AS A DRIVE RECORD'S +$32, which script.c
     * writes as a LONG - the call-save that opcode $0A fills and
     * opcode $0B returns through. Same offset, different kind, which
     * is the reason these are named per struct and not per address. */
    uint16_t search_x SIS_BE; /* +$32 */
    uint16_t search_y SIS_BE; /* +$34 */
    /* WHAT THE MARBLE IS RESTING ON, both written by $160F6 and
     * asserted by the host suite: +$37 is the 8-BIT SUPPORT MASK,
     * one bit per direction, and +$36 the settle state it rides -
     * 1 once settled, 2 when the shell lifts it. $1B5C2 does not
     * read these: it takes the mask from the display block's +$00,
     * which is where $160F6 also leaves it. */
    uint8_t support_state;   /* +$36 */
    uint8_t support_mask;    /* +$37 */
    /* THE SIGHT RUN, THIRD COPY, and this is the one that was never
     * named - thirty unmarked bytes where the other three records
     * already declared theirs. $264D0's `lea (0x38,A2),A0` reaches it
     * for every kind under 2, which is the kind sis_gate passes for a
     * player, and $1E is five six-byte entries with nothing over.
     *
     * NAMING IT IS WHAT MAKES THE OVERRUN UNWRITABLE. While it was a
     * byte blob, tests/test_sight.c could read `0x38 + 5 * 6` and
     * src/phys.c could advance a cursor past the run, and nothing in
     * either spelling looked wrong. See the note at sis_sight's clear
     * loop for what that cost. */
    struct sis_sight_entry sight[5];  /* +$38..+$55 */
    /* WHAT HOLDS THE STEERING BACK, signed, and only in modes 1 and 5.
     * $18056 and $15xxx both form `0x1F - this` and multiply the
     * velocity delta by it, so a bigger byte moves the marble less; in
     * mode 5 the factor floors at 4, and sis_mover clamps it at 0
     * instead. THE NAME IS THE PORT'S - what sets the byte is not
     * established, only what reading it does.
     *
     * NOT THE ACTOR RECORD'S +$56, which is a TARGET ID: $15794 stores
     * a chosen record's index byte there and $14A1C resolves it through
     * $1EFF6. Same offset, different array, and docs/record-format.md
     * argues that one at length - worth saying here so the two are not
     * read as one field. */
    uint8_t drag;            /* +$56 */
    /* THE PARTICLE COUNTDOWN, AND A REQUEST ON THE WAY IN. $13ADE and
     * $13D38 decrement this every call and answer 1 exactly when the
     * decrement leaves zero, which is how a caller learns the effect
     * finished. A value of $64, $65 or $66 arriving here is a REQUEST
     * rather than a count: the ring reseeds it to $30, $18 or $24
     * respectively and zeroes the angle at +$2E.
     *
     * THREE INDEPENDENT SITES NAME IT, which is why this stopped being
     * unk_57: src/respawn.c tests it against the short code, src/slots.c
     * WRITES the mid code to start an effect, and the particle pair
     * consumes both. Three routines over two other records agreeing on
     * the same byte is what a field name is for. sis_marble_rec already
     * calls the same offset `countdown`. */
    uint8_t countdown;       /* +$57 */
    /* The class byte the gate reads, signed: $160F6 takes it as
     * `int c` and w121b8.c tests it against 0. */
    uint8_t cls;             /* +$58 */
    uint8_t unk_59;
    /* A LONG, AND IT HOLDS A SCRIPT POINTER. Three writers agree on
     * the width: src/t6g.c plants `scr0c` here, and both death paths
     * in src/slots.c clear it with a 32-bit store. Named when
     * arm15_down stopped taking a bare slot offset and needed a field
     * to write instead of `slot + 0x5A`. What READS it is not
     * established, so the name says where it lives rather than
     * claiming a role. */
    uint32_t script_5A SIS_BE; /* +$5A */
    uint8_t unk_5E;
    /* THE PACING PAIR FOR THE SCRIPT ABOVE, and sis_rstep is the whole
     * citation: it bumps +$5F, returns while `+$60 > +$5F` as SIGNED
     * bytes, and otherwise clears +$5F and advances script_5A by four.
     * So this is the counter/limit shape the object records carry at
     * +$24/+$25, applied to a player's animation script.
     *
     * Every writer sets all three together: $15052 and $15076 in
     * $14E92 park 0 and 2 beside $20FB6 or $20FAA, and sis_rclass does
     * the same with 2 or 4. */
    uint8_t script_count;    /* +$5F */
    uint8_t script_limit;    /* +$60 */
    uint8_t unk_61;
    /* A SECOND ANIMATION SCRIPT, OVERLAID ON THE RECORD, and two
     * independent witnesses agree on the trio:
     *
     *   sis_rstep WRITES them. At index 9 of the death animation it
     *   parks scr_15f in `effect`, clears `effect_tick` and sets
     *   `effect_on` to 1; thereafter it bumps the tick, and on the
     *   wrap advances `effect` by four - the same cursor-and-pacing
     *   shape script_5A/script_count/script_limit have above.
     *
     *   src/display.c READS them. $27704 and $27708 are two loads
     *   deep off +$62 into sis_emit_sprite with pen $1000, and the
     *   arm is gated on +$67 being non-zero.
     *
     * So +$62 is a sprite script, +$66 paces it and +$67 says whether
     * it draws. The names say that rather than repeating the
     * offsets. */
    uint32_t effect SIS_BE;  /* +$62 */
    uint8_t effect_tick;     /* +$66 */
    uint8_t effect_on;       /* +$67 */
    /* THE TWO BYTES $285B0 PARKS when it grants an award: +$68 to 0 and
     * +$69 to $FF, by $285EC and $285F4. The $FF is the same
     * terminator-shaped value def_cur's first byte takes at $181D0, so
     * these read as "engine fields parked, nothing in progress" rather
     * than as counters. What consumes them is not established; the
     * names say which routine writes them. */
    uint8_t flag68;          /* +$68 */
    uint8_t flag69;          /* +$69 */
    /* THE END-OF-LEVEL BONUS COUNT, IN THOUSANDS, and the name comes
     * from what renders it rather than from what feeds it. $18A88 - the
     * bonus screen - reads this WORD, clamps it at $63, renders the
     * clamped count on one line and `count * $3E8` on another, and adds
     * that product to a $4E20 base. 99 and 1000 are what make it a
     * count of thousands rather than a score.
     *
     * FOUR READERS AND TWO WRITERS, all of them through a player record
     * at the $E2 stride, so this is one field and not four coincidences
     * at one offset:
     *
     *   $1924E   adds 3 for every enemy the marble snatches
     *   $10870   adds 1 per tick while the count-up animates, five
     *            times for the five it draws
     *   $18A88   the bonus render above, twice
     *   $1BBAA   gates its arm on `2 < this < 7`, which is to say the
     *            screen after one snatch or two but not three
     *
     * Every one of them reaches it as a WORD; the two bytes after it
     * are separate and still unnamed. */
    uint16_t bonus_units SIS_BE; /* +$6A */
    /* A BYTE WITH PADDING, not a word, and the note above this pair
     * already said so: "the two bytes after it are separate and still
     * unnamed". The declaration disagreed with its own comment. $25AF4
     * is `move.b #0x9,(0x6c,A2)`, a BYTE store, so the word spelling
     * forced sis_setup to reach past the type to write what the ROM
     * writes. The byte at +$6D is the pad the compiler inserted after
     * it, not a second field: naming it `pad_` says that, where
     * `unk_6D` would have invited somebody to use it. Nothing read the
     * word spelling. */
    uint8_t unk_6C;
    uint8_t pad_6D;
    /* THE SAME NAVIGATION CURSOR THE MARBLE RECORD CARRIES, and the
     * name is deliberately the marble record's. $1815A walks the
     * attract script through a PLAYER record - both its callers,
     * $17F66 and $253EC, come off $400018 on the $E2 stride - and
     * writes $FF over this field's FIRST BYTE at $181D0 to terminate
     * the chase in place. $251DE zeroes the same byte when it respawns
     * a player. The two arrays agree here and part company at +$74,
     * where the windrose below starts and the marble record's ext_idx
     * does not fit. */
    /* BYTES ON PURPOSE, where the neighbors are typed: the ROM
     * writes this one a byte at a time. $181D0 puts $FF over the
     * first to terminate a chase in place and the +$70 clear touches
     * index 2, so a long here would make both into masks. */
    uint8_t def_cur[4];      /* +$6E */
    uint16_t unk_72 SIS_BE;
    /* THE WIND ROSE: eight direction vectors, three axes, stored as
     * three parallel runs of words. One array rather than three named
     * ones because the ROM strides BETWEEN them ($74 to $84 to $94)
     * and because GCC will not take the address of a reverse-order
     * array, so `uint16_t *b = rose_y` cannot be written at all.
     * Index it with SIS_ROSE_X, _Y and _Z. */
    uint16_t rose[3][8] SIS_BE; /* +$74  x from $1D3F4, y from $1D3FC */
    /* THE FOUR DIRECTION DESCRIPTORS $1C014 SORTS THE WINDROSE INTO,
     * and the width is exactly right rather than nearly: its last loop
     * starts at +$A4 and advances by SIX four times, writing three
     * words each, which lands on +$BC - the score below - with nothing
     * to spare. Word 0 is an angle out of SIS_ORITAB_ADDR, words 1 and
     * 2 a screen pair biased by scr_x and scr_y. */
    struct sis_desc desc[4]; /* +$A4..+$BB */
    /* THE PER-PLAYER SCORE, and the evidence is the pair of routines
     * that move it: $28608 adds a delta here and then sets a bit in
     * SIS_SCORE_REQUEST_ADDR indexed by this record's own +$19, which
     * is the upload request. */
    uint32_t score SIS_BE;   /* +$BC */
    uint32_t unk_C0 SIS_BE;
    /* THE METER THAT PAYS INTO IT, signed. $261BC interpolates the
     * curve at SIS_RESCALE_CURVE_ADDR by the speed magnitude and adds
     * the result here; every time the total passes $A0 it subtracts
     * $A0 and credits `score` by 10. The name is for that mechanism,
     * not for what the meter means to a player. */
    uint16_t score_acc SIS_BE; /* +$C4 */
    /* THE STEERING PAIR, signed, and NOTE THE ORDER: $18008 moves +$C6
     * to sis_effortpair+$2 and $18010 moves +$C7 to sis_effortpair+$0,
     * so the pair arrives at the cell crossed over. $17F66 then reads
     * the cell back rather than these, which is why it is the cell and
     * not the record that $180BE writes in the two-player case. */
    uint8_t steer_y;         /* +$C6  -> sis_effortpair+$2 */
    uint8_t steer_x;         /* +$C7  -> sis_effortpair+$0 */
    uint16_t unk_C8 SIS_BE;
    /* +$CA picks WHICH of the two basis vectors gets renormalized:
     * $1771E rescales a vector only when `slot[0xCA] == i`, and
     * $25B40 clears it so the choice starts at the first. */
    uint8_t rose_sel;        /* +$CA */
    uint8_t unk_CB;
    /* AN ABSOLUTE ADDRESS, not a slot offset, and read as two words the
     * way the ROM reads it. Only mode 8 looks at it: $1C014 fetches the
     * long AT the target and recognises $215C6 and $215EA, each scaling
     * rose_z differently. $2571A is what plants $216AA here. The name
     * says what the target is used to tell apart and no more. */
    uint32_t shape SIS_BE;   /* +$CC */
    /* TWO BYTES for the same reason as +$6C: $25A9E is
     * `move.b D0b,(0xd1,A2)`, so the ROM writes the SECOND of these on
     * its own. Nothing read the word spelling. */
    uint8_t unk_D0;
    uint8_t unk_D1;
    /* THE RESPAWN COUNT, AND IT IS A PENALTY. $25C6C is
     * `addq.w #1,(0xd2,A2)` and fires only on sis_rspawn's sub-op 4,
     * the full respawn; $18A88's bonus screen then reads this WORD,
     * clamps it at $14, renders the clamped count and `count * $3E8`,
     * and SUBTRACTS that product from the bonus total it added
     * bonus_units into above. So twenty respawns is where the penalty
     * stops growing, at a thousand points each.
     *
     * The name is what increments it, not what it costs: $25C6C counts
     * respawns and the screen decides they are deaths. */
    uint16_t respawns SIS_BE; /* +$D2 */
    /* THE AWARD LONG, copied straight out of sis_awardlong by $285E4's
     * `move.l $0(a0,d0.w),$d4(a2)` - one long per award index, and the
     * only thing $285B0 writes that is not a flag. */
    uint32_t award SIS_BE;   /* +$D4 */
    /* Set to 1 by $285FA at the end of the same routine, which is the
     * last thing it does. A request bit for whatever consumes `award`;
     * sis_accum writes its own +$BC request separately. */
    uint8_t flag_d8;         /* +$D8 */
    uint8_t unk_D9[9];
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_player_rec, h) == 0x00);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, scr_x) == 0x1E);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, scr_y) == 0x20);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, anchor_x) == 0x2E);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, anchor_y) == 0x30);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, respawn_group) == 0x1D);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, bonus_units) == 0x6A);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, search_x) == 0x32);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, search_y) == 0x34);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, drag) == 0x56);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, cls) == 0x58);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, script_5A) == 0x5A);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, respawns) == 0xD2);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, script_count) == 0x5F);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, script_limit) == 0x60);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, support_state) == 0x36);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, support_mask) == 0x37);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, effect) == 0x62);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, effect_tick) == 0x66);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, effect_on) == 0x67);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, flag68) == 0x68);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, flag69) == 0x69);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, def_cur) == 0x6E);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, award) == 0xD4);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, flag_d8) == 0xD8);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, rose) == 0x74);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, rose[1]) == 0x84);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, rose[2]) == 0x94);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, score) == 0xBC);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, score_acc) == 0xC4);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, steer_y) == 0xC6);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, steer_x) == 0xC7);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, desc) == 0xA4);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, rose_sel) == 0xCA);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, shape) == 0xCC);
SIS_CT_ASSERT(sizeof(struct sis_player_rec) == 0xE2);

/* ---- struct sis_scroll_rec's claim, checked against both kinds ----
 *
 * THESE ARE THE PROOF, AND THEY FAIL IF EITHER KIND MOVES. $1B9CC is
 * handed a marble record by $15A12 and a player record by five other
 * callers, so the overlay is only honest while all three positions
 * line up in both - and both were named independently, before this
 * struct existed. The marble's triple is clear_1E/clear_22/unk_26;
 * the player's head long is scr_x over scr_y, which is the pair
 * $1BA6A packs. */
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, clear_1E) ==
              offsetof(struct sis_scroll_rec, hist));
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, cls) ==
              offsetof(struct sis_scroll_rec, cls));
SIS_CT_ASSERT(offsetof(struct sis_player_rec, scr_x) ==
              offsetof(struct sis_scroll_rec, hist));
SIS_CT_ASSERT(offsetof(struct sis_player_rec, cls) ==
              offsetof(struct sis_scroll_rec, cls));
/* And the overlay never reaches past either kind. */
SIS_CT_ASSERT(sizeof(struct sis_scroll_rec) <=
              sizeof(struct sis_marble_rec));
SIS_CT_ASSERT(sizeof(struct sis_scroll_rec) <=
              sizeof(struct sis_player_rec));

/* The three particle request codes and the tick totals they select.
 * HERE AND NOT IN particles.c BECAUSE THEY CROSS FILES: src/slots.c
 * writes SIS_PARTICLE_REQ_MID to start an effect and src/respawn.c
 * tests SIS_PARTICLE_REQ_SHORT, so the protocol belongs beside the
 * `countdown` field it is written to rather than inside the one file
 * that decodes it. The ring's own geometry stays private to
 * src/particles.c.
 *
 * The names come from the durations rather than from the effect,
 * because one request code is accounted for and the other two are not.
 * WHAT THE SHORT CODE IS: playing the patched cartridge and driving the
 * marble off an edge runs the particle pair, and what it draws is the
 * marble coming back together. That matches the code, which is the
 * reason to believe it: src/respawn.c is the fall-recovery path and it
 * is the writer that tests this code, so the routine the player sees on
 * a fall is the routine the fall handler asks for. The LONG and MID
 * codes have no such witness yet, which is why the names stay generic:
 * three durations and two modes is more machinery than one animation
 * needs, so something else very likely asks for it. */
#define SIS_PARTICLE_REQ_LONG 0x64
#define SIS_PARTICLE_REQ_SHORT 0x65
#define SIS_PARTICLE_REQ_MID 0x66
#define SIS_PARTICLE_TICKS_LONG 0x30u
#define SIS_PARTICLE_TICKS_SHORT 0x18u
#define SIS_PARTICLE_TICKS_MID 0x24u

#define SIS_PLAYER_AT(f) ((uint32_t)offsetof(struct sis_player_rec, f))
#define SIS_PLAYER_STRIDE ((uint32_t)sizeof(struct sis_player_rec))

/* ---- the HUD record: two on a $0C stride at sis_hudrec ----
 *
 * NO PREFIX. This kind does NOT embed sis_rec_head - it is twelve
 * bytes with its own shape, which is why it is declared here rather
 * than composed. The map already knew the array: sis_hudrec says "two
 * HUD records type $2A indexes on a $0C stride", and $189E2 walks the
 * same base against sis_nslots, so there is one per player.
 *
 * EVERY FIELD IS READ OFF $18A1E, which is the whole of what touches
 * it, and every width is an instruction rather than an inference:
 * $18A3A and $18A3C are `move.w` out of +$0 and +$2, $18A48 a `move.w`
 * out of +$4, $18A7E a `move.l` into +$6, and $18A32 a `cmpi.b` on +$A.
 * The twelfth byte is not touched by anything.
 *
 * THE ORDER PAIR IS THE GAME'S ONE SHAPE FOR THIS, computed the same
 * way in three places: hi is (pos_y - pos_x) + $88 and lo is
 * sis_h97e + height + $54 - (pos_x + pos_y)/2. sis_pubreq writes it to
 * a drive record's +$4E and $18972 to its own record's +$0C. */
struct sis_hud_rec {
    /* THE PAIR THE DISPLAY GLOBALS TAKE: $18A3A copies these two
     * straight to sis_dispblock's +$26 and +$28, the same cells
     * sis_pubreq's pub_x and pub_y are. */
    uint8_t pos_x[2];        /* +$0 */
    uint8_t pos_y[2];        /* +$2 */
    uint8_t height[2];       /* +$4  added to sis_h97e for lo */
    uint8_t order[4];        /* +$6  hi<<16 | lo */
    /* MINUS ONE IS DEAD, and it is the routine's first test - a record
     * holding $FF is skipped before the display globals are touched at
     * all, so a dead entry cannot disturb the pair. */
    uint8_t live;            /* +$A */
    uint8_t pad;             /* +$B  nothing reads it */
};

SIS_CT_ASSERT(offsetof(struct sis_hud_rec, pos_y) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_hud_rec, height) == 0x4);
SIS_CT_ASSERT(offsetof(struct sis_hud_rec, order) == 0x6);
SIS_CT_ASSERT(offsetof(struct sis_hud_rec, live) == 0xA);
SIS_CT_ASSERT(sizeof(struct sis_hud_rec) == 0x0C);

#define SIS_HUD_AT(f) ((uint32_t)offsetof(struct sis_hud_rec, f))
#define SIS_HUD_STRIDE ((uint32_t)sizeof(struct sis_hud_rec))

/* ---- the clock: a five-byte SUB-record, not an array entry ----
 *
 * $28C38's whole subject, and it appears TWO WAYS: embedded at +$6A of
 * each animation record, where $28AB2's walk reaches it as `rec + 106`,
 * and standing alone as the aux clock $28BF0 ticks. So this kind has no
 * stride of its own and nothing indexes it - which is why the assert
 * below pins sizeof at FIVE rather than rounding to six. Five is what
 * is established; a sixth byte would be a guess about whatever follows,
 * and the two instances have different things after them.
 *
 * A CASCADE OF THREE, read off $28C3E through $28C76: `tick` counts
 * down and reloads to 5, carrying into `tenths`, which counts 9 down to
 * 0 and carries into `count`. Each test is on SIGN and not zero, so a
 * reload of 5 gives SIX steps - $28C4E is `bmi`, not `beq`. */
struct sis_clock {
    /* THE DISPLAYED COUNTER. Reaching -1 is what sets the expiry bit;
     * $28C6E ORs bit 0 and FALLS THROUGH to bit 1, so an expiry
     * reports both. */
    uint8_t count[2];        /* +$0 */
    uint8_t tenths;          /* +$2  9 down to 0 */
    uint8_t unk_3;
    /* $FF DISABLES THE WHOLE CASCADE, tested first at $28C3E, which is
     * how both callers park a finished clock. */
    uint8_t tick;            /* +$4 */
};

SIS_CT_ASSERT(offsetof(struct sis_clock, tenths) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_clock, tick) == 0x4);
SIS_CT_ASSERT(sizeof(struct sis_clock) == 0x5);

#define SIS_CLOCK_AT(f) ((uint32_t)offsetof(struct sis_clock, f))

/* ---- the actor record: four on a $60 stride at $401302 ----
 *
 * $1493C holds the base as an immediate and steps it by $60 four
 * times, so both the count and the stride are the ROM's.
 *
 * "ACTOR" AND NOT "FOE", which is what the port's own routine names
 * say. The array demonstrably holds the Marble Munchers - the
 * collision regression displaced exactly these records - but nothing
 * establishes that all four entries are hostile, and "foe" asserts
 * it. The ROM distinguishes the player: player slots are a separate
 * kind at $400018 on a $E2 stride and marbles another at $4009A4 on
 * $7C, so this array is non-player animated things, which is all the
 * name should claim. sis_foetick and the rest keep their names for
 * now - tools/memmap.py, routines.rhai and redirects.txt key on them,
 * and a rename is its own commit.
 *
 * Fields marked unk are untraced; they are declared so the members sum
 * to the stride and are NOT given accessors - naming a field nobody
 * has read is how a plausible guess gets into a header. */
struct sis_actor_rec {
    struct sis_rec_head h; /* +$00..+$1B, shared with every kind */
    uint8_t anim[4];    /* +$1C  animation script pointer */
    uint8_t unk_20[4];
    uint8_t counter;    /* +$24  bumped every tick */
    uint8_t limit;      /* +$25  the counter's limit */
    uint8_t step;       /* +$26  signed, scaled by 4 onto seq_cur */
    uint8_t chase;      /* +$27  the chase runs on 6 through $25 */
    uint8_t clear_28[4];/* +$28  $14D22 zeroes it on a plant */
    /* THE SIGHT RUN AGAIN, at this record's own offset: $264DE/$264E0
     * is `movea.l A2,A4` then `lea (0x2c,A4),A0` for kind 2, which is
     * the kind sis_150d0 passes with an actor record. Called
     * `trail[5][6]` before, on the same reasoning the marble record's
     * +$38 carried - $14D2E clearing five six-byte slots - and the
     * same correction applies: the clear shows the shape, the builder
     * shows the purpose. The padding here used to be one unk_28[$22]
     * blob and it splits into 4 + 5*6 with nothing left over. */
    struct sis_sight_entry sight[5];  /* +$2C..+$49 */
    /* THE SAME TWO POINTERS THE MARBLE RECORD CALLS def_base AND
     * def_cur, and they were already named for a waypoint walk
     * before $14C46 was read. The spawner writes one pointer to
     * both: a fixed head and a cursor that moves. */
    uint8_t way_head[4];/* +$4A */
    uint8_t way_cur[4]; /* +$4E */
    /* THE TRIGGER SPAN, from the spawn entry's first two bytes, and
     * what the kill sweep at $14D8A queries. Not a position. */
    uint8_t span_lo[2]; /* +$52 */
    uint8_t span_hi[2]; /* +$54 */
    /* +$56 indexes TYPE 1's table at $1EFF6, which holds the two
     * PLAYER slots - so an actor's target is a player. Read as a
     * signed word and not bounds-checked, and type 2's table is
     * adjacent, so 2 or 3 would reach a marble. */
    uint8_t target[2];  /* +$56 */
    uint8_t seq_cur[4]; /* +$58  walks longs, rewinds on $FFFFFFFF */
    uint8_t seq_head[4];/* +$5C  the rewind target */
};

/* The offsets docs/record-format.md documents, and the stride $1493C
 * establishes. If one of these fails, either the table in that
 * document or the padding above is wrong. */
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.vel_x) == 0x00);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.vel_y) == 0x04);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.pos_y) == 0x10);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.ground) == 0x14);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.status) == 0x18);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.mode) == 0x1A);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, h.spawn_attr) == 0x1B);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, anim) == 0x1C);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, counter) == 0x24);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, limit) == 0x25);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, step) == 0x26);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, chase) == 0x27);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, clear_28) == 0x28);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, sight) == 0x2C);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, span_lo) == 0x52);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, span_hi) == 0x54);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, way_head) == 0x4A);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, way_cur) == 0x4E);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, target) == 0x56);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, seq_cur) == 0x58);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, seq_head) == 0x5C);
SIS_CT_ASSERT(sizeof(struct sis_actor_rec) == 0x60);

#define SIS_ACTOR_AT(f) ((uint32_t)offsetof(struct sis_actor_rec, f))

/* The stride, so a walk can say what it steps by. */
#define SIS_ACTOR_STRIDE ((uint32_t)sizeof(struct sis_actor_rec))
/* FOUR, AND THE BASE. Two routines load it as an immediate - $14EE8
 * and $1494E both `movea.l #0x401302,A3` - and they are the only
 * references the ROM has to the address at all. $10392's clear states
 * the geometry the usual way and board.c held the same long as
 * B_FOES. Spelled off sis_cells at +$866, which is where 25 x $56 of
 * drive records ends. */
#define SIS_ACTOR_COUNT 4
#define SIS_ACTOR_ADDR (SIS_ACTORREC_ADDR)

/* ---- the mem-free accessors ----
 *
 * These take ONLY the record address and reach it through SIS_AT:
 * absolute on a board, sis_host_image + a on a host. They are what a
 * routine uses once it is in ROM3, because `mem[rec + n]` with a
 * NULL base is arithmetic on a null pointer - undefined however
 * reliably it has worked, and what ROM3_SLOT exists to avoid.
 *
 * A HOST TEST MUST SET sis_host_image to the same buffer it stages,
 * or a routine that mixes these with a `mem` parameter reads two
 * different memories. tests/test_dchain.c does, and says so.
 *
 * The `mem`-taking family below stays for routines not yet moved:
 * converting a call site to one of these changes the ACCESS PATH,
 * where the others are a pure rename. */

#define SIS_REC_GET8(f)                                               \
    static inline uint8_t rec_##f(uint32_t rec)                       \
    {                                                                 \
        return at_b(rec + SIS_REC_AT(f));                             \
    }                                                                 \
    static inline void rec_set_##f(uint32_t rec, uint8_t v)           \
    {                                                                 \
        *SIS_AT(rec + SIS_REC_AT(f)) = v;                             \
    }

SIS_REC_GET8(status)
SIS_REC_GET8(index)
SIS_REC_GET8(mode)

/* The marble record's own fields, mem-free like drv_*. The head's
 * status, index, mode, spawn_attr, pos_x and pos_y come from rec_*
 * above and are NOT repeated here. */
#define SIS_MRB_GET32(f)                                              \
    static inline uint32_t mrb_##f(uint32_t rec)                      \
    {                                                                 \
        return at_u32(rec + SIS_MARBLE_AT(f));                        \
    }                                                                 \
    static inline void mrb_set_##f(uint32_t rec, uint32_t v)          \
    {                                                                 \
        at_put32(rec + SIS_MARBLE_AT(f), v);                          \
    }

#define SIS_MRB_GET16(f)                                              \
    static inline uint16_t mrb_##f(uint32_t rec)                      \
    {                                                                 \
        return at_u16(rec + SIS_MARBLE_AT(f));                        \
    }                                                                 \
    static inline void mrb_set_##f(uint32_t rec, uint16_t v)          \
    {                                                                 \
        at_put16(rec + SIS_MARBLE_AT(f), v);                          \
    }

SIS_MRB_GET32(def_base)
SIS_MRB_GET32(def_cur)
SIS_MRB_GET16(span_lo)
SIS_MRB_GET16(span_hi)

/* The list entry and the graph node are ROM data, so these are reads
 * only. A node's x and y are SIGNED - $15AAC sign-extends both
 * before shifting - and so are an entry's span bytes, which $15A5A
 * compares against a signed coordinate. */
static inline int8_t spn_lo(uint32_t e)
{
    return (int8_t)at_b(e + SIS_SPAWN_AT(lo));
}

static inline int8_t spn_hi(uint32_t e)
{
    return (int8_t)at_b(e + SIS_SPAWN_AT(hi));
}

static inline uint32_t spn_def(uint32_t e)
{
    return at_u32(e + SIS_SPAWN_AT(def));
}

static inline uint8_t spn_attr(uint32_t e)
{
    return at_b(e + SIS_SPAWN_AT(attr));
}

static inline int8_t nod_x(uint32_t n)
{
    return (int8_t)at_b(n + SIS_NODE_AT(x));
}

static inline int8_t nod_y(uint32_t n)
{
    return (int8_t)at_b(n + SIS_NODE_AT(y));
}

#define SIS_DRV_GET8(f)                                               \
    static inline uint8_t drv_##f(uint32_t rec)                       \
    {                                                                 \
        return at_b(rec + SIS_DRIVE_AT(f));                           \
    }                                                                 \
    static inline void drv_set_##f(uint32_t rec, uint8_t v)           \
    {                                                                 \
        *SIS_AT(rec + SIS_DRIVE_AT(f)) = v;                           \
    }

/* sis_ptr, NOT uint32_t: all five fields this is instantiated for
 * (script_pc, script_src, frame_cur, head, head_alt) hold addresses,
 * so the accessor answers the same type the member is declared with. */
#define SIS_DRV_GET32(f)                                              \
    static inline sis_ptr drv_##f(uint32_t rec)                       \
    {                                                                 \
        return at_u32(rec + SIS_DRIVE_AT(f));                         \
    }                                                                 \
    static inline void drv_set_##f(uint32_t rec, sis_ptr v)           \
    {                                                                 \
        at_put32(rec + SIS_DRIVE_AT(f), v);                           \
    }

SIS_DRV_GET8(flag1e)
SIS_DRV_GET8(flavor)
SIS_DRV_GET8(count_a)
SIS_DRV_GET8(limit_a)
SIS_DRV_GET8(count_b)
SIS_DRV_GET8(limit_b)
SIS_DRV_GET8(tick)
SIS_DRV_GET32(script_pc)
SIS_DRV_GET32(script_src)
SIS_DRV_GET32(frame_cur)
/* NO ACCESSOR FOR frame_pub, deliberately. Its one writer reaches it
 * through the typed pointer in sis_pubreq and its seven readers are
 * all in display.c, which spells every drive field as a raw offset
 * off `rr`. A `drv_frame_pub` would have no caller, and this list is
 * otherwise exactly the fields dchain.c walks by offset. */
SIS_DRV_GET32(head)
SIS_DRV_GET32(head_alt)

static inline uint16_t drv_countdown(uint32_t rec)
{
    return at_u16(rec + SIS_DRIVE_AT(countdown));
}

static inline void drv_set_countdown(uint32_t rec, uint16_t v)
{
    at_put16(rec + SIS_DRIVE_AT(countdown), v);
}

static inline uint32_t rec_vel_x(uint32_t rec)
{
    return at_u32(rec + SIS_REC_AT(vel_x));
}

static inline uint32_t rec_vel_y(uint32_t rec)
{
    return at_u32(rec + SIS_REC_AT(vel_y));
}

static inline uint32_t rec_pos_x(uint32_t rec)
{
    return at_u32(rec + SIS_REC_AT(pos_x));
}

static inline void rec_set_pos_x(uint32_t rec, uint32_t v)
{
    at_put32(rec + SIS_REC_AT(pos_x), v);
}

static inline uint32_t rec_pos_y(uint32_t rec)
{
    return at_u32(rec + SIS_REC_AT(pos_y));
}

static inline void rec_set_pos_y(uint32_t rec, uint32_t v)
{
    at_put32(rec + SIS_REC_AT(pos_y), v);
}

/* ---- the accessors ----
 *
 * Unprefixed, matching slots.c's own file-local foe_target/foe_ground
 * rather than the sis_ exported names: these generate no code of their
 * own and exist to keep an offset from being spelled twice.
 *
 * `rec` is the record BASE. Every long goes through rd_be32/wr_be32
 * because a record is big-endian in work RAM and the host build has no
 * SIS_NATIVE_MEMBUS. */

/* THEY TAKE THE RECORD, not an image base and an offset into it. The
 * pair was a base plus an address and the base was `mem` - the thing
 * every routine in this port is losing - while the record type with
 * these very fields in it is declared above. So the accessor names the
 * field on the record, the caller holds one pointer, and nothing has to
 * be told where memory starts. */
#define SIS_ACTOR_GET32(f, d)                                         \
    static inline uint32_t act_##f(const struct sis_actor_rec *rec)   \
    {                                                                 \
        return rd_be32(rec->d);                                       \
    }                                                                 \
    static inline void act_set_##f(struct sis_actor_rec *rec,         \
                                   uint32_t v)                        \
    {                                                                 \
        wr_be32(rec->d, v);                                           \
    }

#define SIS_ACTOR_GET8(f, d)                                          \
    static inline uint8_t act_##f(const struct sis_actor_rec *rec)    \
    {                                                                 \
        return rec->d;                                                \
    }                                                                 \
    static inline void act_set_##f(struct sis_actor_rec *rec,         \
                                   uint8_t v)                         \
    {                                                                 \
        rec->d = v;                                                   \
    }

/* THE FIVE LONGS THAT WERE HERE ARE GONE. vel_x, vel_y, pos_x, pos_y
 * and ground are union sis_fixed now, so `rec->h.pos_x.all` is the
 * read and `.w.whole` the pixel coordinate: an act_ wrapper around
 * rd_be32 would only hide which half it meant. seq_cur and seq_head
 * stay below, still byte arrays, because a pointer is not a position. */
SIS_ACTOR_GET32(seq_cur, seq_cur)
SIS_ACTOR_GET32(seq_head, seq_head)
SIS_ACTOR_GET8(status, h.status)
SIS_ACTOR_GET8(mode, h.mode)
SIS_ACTOR_GET8(spawn_attr, h.spawn_attr)
SIS_ACTOR_GET8(counter, counter)
SIS_ACTOR_GET8(limit, limit)
SIS_ACTOR_GET8(step, step)
SIS_ACTOR_GET8(chase, chase)

/* The two signed reads the tick routine makes. $14996 and $149A6 load
 * these with `move.b` into a byte and compare SIGNED, so the sign
 * extension is the ROM's and not a convenience. */
static inline int8_t act_step_s(const struct sis_actor_rec *rec)
{
    return (int8_t)act_step(rec);
}

static inline int8_t act_chase_s(const struct sis_actor_rec *rec)
{
    return (int8_t)act_chase(rec);
}

/* THE RECORD TABLE, which has to come last.
 *
 * tools/memmap.py's RECORDS table binds each type tag to its array, its
 * struct, its count and its ROM pointer table, and generates this file
 * from it. Everything it can settle itself - that a row names a real
 * cell, that the cell is RAM, that the pointer table holds exactly one
 * long per record - it settles before writing anything. What is left is
 * the stride, because only a compiler knows what a struct is, and that
 * is the assert below: the map says how long the array is and how many
 * records are in it, this header says how big one record is, and the
 * two are written in different files for different reasons.
 *
 * Included HERE, at the foot, because it needs every struct above it to
 * be defined and memmap.h's macros to be in scope, and because this
 * header has 20 includers - so the check compiles in every host test
 * and every ROM3 object rather than waiting for somebody to opt in. An
 * assert in a header nothing includes is the check that cannot fail.
 *
 * The counts here are generated. Where this file still defines one by
 * hand - SIS_DRIVE_COUNT and its siblings - that is the older spelling
 * and the two agree only because somebody kept them agreeing; they are
 * being migrated onto these.
 */
#include "recmap.h"

#endif /* SISYPHUS_RECORDS_H */
