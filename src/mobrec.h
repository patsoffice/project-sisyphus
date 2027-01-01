/* The records a motion object resolves to, one type per kind.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * $1B12A dispatches on a display-list entry's kind byte and reads the
 * record behind it to work out the box. Each kind has its own array, its
 * own stride and its own extra fields, so each gets its own type here.
 *
 * NO SHARED PREFIX STRUCT, DELIBERATELY. Every one of these carries the
 * same position triple at +$0C, +$10 and +$14, and factoring that into a
 * common leading struct is exactly the `sis_rec_head` shape this project
 * threw out: a struct whose reason for existing is to be passed around
 * rather than because Atari read through one. $1B12A reaches the triple
 * through a per-kind pointer, which says the fields are in each record
 * and says nothing about whether Atari's source factored them. The
 * repetition below is the honest reading.
 *
 * WHAT IS DECLARED IS WHAT IS REACHED. These are overlays on Atari's
 * layout, not full transcriptions: each type names the fields $1B12A
 * touches, pads the rest, and asserts its size against the stride the
 * map measured. A later routine that reads further fills in its own
 * reserved run.
 *
 * THE NAMES ARE THE MAP'S, not Atari's, and `mobrec` is this file's own
 * coinage for "the records a motion object points at". Renaming follows
 * understanding, as display_mob's did.
 */

#ifndef SISYPHUS_MOBREC_H
#define SISYPHUS_MOBREC_H

#include <stddef.h>
#include <stdint.h>

#include "membus.h"  /* sis_ptr, which membus.h's own note wrote for these */
#include "romabi.h"

/* THE SPRITE FOOTPRINT, four signed bytes at +4 through +7 of whatever
 * a record's frame cursor points at. $1B224 through $1B23A reads all
 * four with `move.b` then `ext.w`, so they are SIGNED, and the first
 * pair is an offset while the second is an extent: $1B23C adds +4 and
 * +5 to the position and the tail adds +6 and +7 to the result.
 *
 * ONLY THE FOUR ARE NAMED. Bytes 0 to 3 are read by nothing $1B12A
 * reaches, so they are reserved rather than guessed at.
 *
 * THERE WERE TWO OF THIS STRUCT UNTIL $13966 NEEDED BOTH HEADERS.
 * scriptdata.h declared its own, $0C long against the 8 here, naming the
 * same four bytes box_x, box_y, box_w and box_h - the same reading, an
 * offset pair and an extent pair, under other names - and asserting a
 * size this one did not have. Nothing read those names, so this is the
 * copy that survived; what it gained from the other is the +$08 field
 * and the real $0C extent. The collision was invisible while no
 * translation unit included both.
 *
 * +$08 IS THE PART LIST, with the horizontal flip in bit 0. That was
 * "a ROM address and nothing more is claimed about it" until $1A8D2
 * was ported and turned out to be what walks it. */
/* HOW A CARRIED FRAME LIST NAMES ITS ENTRIES. A list is frame pointers
 * ended by $FFFFFFFF, and the terminator is an ENTRY rather than a
 * sentinel outside the array: sis_anim_step walks four bytes at a time
 * and stops on it.
 *
 * SIS_FRAME_AT is for a frame still in Atari's ROM, which is all of them
 * today. Each becomes &sis_frame_x as the frames are carried, and the
 * macro going unused is how that finishes. */
#define SIS_FRAME_AT(a) ((const struct sis_frame *)(a))
#define SIS_FRAME_END ((const struct sis_frame *)0xFFFFFFFFUL)

struct sis_frame {
    /* +$00 AND +$01 ARE THE POSITION BASES, which $1A8D2 adds to the
     * dx and dy it is handed before encoding either: $1A90C and $1A912
     * read them with `move.b` and widen with `ext.w`, so both are
     * SIGNED and a sprite group hangs left of and above its anchor as
     * readily as right and below. This comment used to say the pair was
     * "read signed by the ROM, unread here", which was true until the
     * emitter was ported; the reading has not changed, only who does
     * it.
     *
     * AND sight.c AGREES INDEPENDENTLY, which is the corroboration
     * worth having: $265C4's chain adds +$00 to a record's screen
     * COLUMN and +$01 to its screen ROW, the same two bases against a
     * different anchor. Two unrelated readers reaching the same
     * reading is what fixes these names rather than one port's guess.
     *
     * +$02 AND +$03 ARE NOT RESERVED EITHER and are not named, because
     * only one reader has an opinion: sight.c takes +$02 greater than 2
     * as selecting a span of 5 over 3, and +$03 shifted left three as a
     * bound. Both signed. The emitter does not read either. */
    int8_t base_x;           /* +$00 */
    int8_t base_y;           /* +$01 */
    int8_t unk_02;           /* +$02  sight.c's span selector */
    int8_t unk_03;           /* +$03  sight.c's y bound, times 8 */
    int8_t off_x;            /* +$04 */
    int8_t off_y;            /* +$05 */
    int8_t ext_x;            /* +$06 */
    int8_t ext_y;            /* +$07 */
    /* +$08 IS THE PART LIST, AND BIT 0 IS THE HORIZONTAL FLIP. $1A91A
     * reads the long and $1A91E clears bit 0 with `bclr.l`, testing the
     * bit it cleared: set means the group is mirrored, which turns the
     * emitter's x step from +$100 to -$100 and ors $8000 into every
     * part's y word. So the address is always even and the odd bit is
     * carrying a flag rather than an address.
     *
     * A POINTER, which is what the source we are recovering had. It was
     * a uint32_t while every frame lived in Atari's ROM and the only way
     * to reach one was to reinterpret bytes at an address; now the
     * frames are ours, romdata.py writes the group's name here and the
     * linker relocates it. The flip is spelled `group + 1`, which is the
     * same address as `| 1` because a group is aligned to two, and
     * unlike `| 1` it is a constant expression.
     *
     * NO scalar_storage_order ON THIS STRUCT, for the same reason
     * sis_script_stream carries none: GCC rejects a pointer constant in
     * a reverse-order struct, and every other member here is an int8_t,
     * which has no byte order to get wrong. */
    const uint8_t *parts;   /* +$08 */
};

/* $0C AND NOT 8, which is what the deleted copy in scriptdata.h knew and
 * this one did not. tools/memmap.py excuses sis_frame from a row of its
 * own only while some header asserts a size for it, so this assert is
 * what that excuse stands on: removing it fails the map rather than
 * quietly leaving the type unchecked. */
SIS_LAYOUT_ASSERT(sizeof(struct sis_frame) == 8 + sizeof(const uint8_t *));
SIS_LAYOUT_ASSERT(offsetof(struct sis_frame, off_x) == 0x04);
SIS_LAYOUT_ASSERT(offsetof(struct sis_frame, base_x) == 0x00);
SIS_LAYOUT_ASSERT(offsetof(struct sis_frame, base_y) == 0x01);
SIS_LAYOUT_ASSERT(offsetof(struct sis_frame, parts) == 0x08);
SIS_LAYOUT_ASSERT(offsetof(struct sis_frame, ext_y) == 0x07);

/* A FRAME CURSOR IS A POINTER TO A POINTER, and every arm that has one
 * dereferences twice: $1B1E4 is `movea.l (0x58,A2),A4` and $1B1E8 is
 * `movea.l (A4),A1`. The record holds where in a frame list the
 * animation currently sits; the list holds the frames. So the member
 * below is `struct sis_frame **` in Atari's terms, spelled as sis_ptr
 * for the reason membus.h records, and following it takes TWO hops.
 *
 * AND THE FRAME CAN BE -1. $1B214 compares the fetched pointer against
 * a `moveq -0x1` and takes a default box when it matches, so the list
 * carries an explicit "no frame" entry rather than a null. The test is
 * on the LONG the list holds, before any SIS_AT, which is why this is a
 * sis_ptr constant and not a pointer one: on a host SIS_AT($FFFFFFFF)
 * is an address far outside the image and comparing it would be the
 * fixture's arithmetic rather than the ROM's. */
#define SIS_FRAME_NONE ((sis_ptr)0xFFFFFFFFu)

/* EVERY CURSOR MEMBER CARRIES SIS_BE, and two of them cannot do without
 * it: the drive record's sits at +$3E and the acid record's at +$3A,
 * neither of which is four-byte aligned, so a host compiler pads ahead
 * of a bare uint32_t and slides every field under it. The assert on the
 * stride is what caught that, which is the whole reason the sizes below
 * are asserted rather than trusted. $1B12A reads these with `movea.l`
 * at an even address, which the 68010 is content with. */

/* WHAT $264AA APPENDS, six bytes at a time. The walk writes through the
 * cursor and stores it back, so the cursor runs word by word and crosses
 * from one of these into the next; six bytes is the step the clear below
 * takes, which is what sets the record's width.
 *
 * ONLY THE FIRST WORD IS CLEARED. $264F6 is `clr.w (A0)` then
 * `addq.l #6,A0`, one word per six bytes and not three, so a reader
 * tells an unused entry by its first word alone and the other two hold
 * whatever the last level left there. Clearing all three is a port bug
 * that no host fixture reading back only the first word can see.
 *
 * THE LAST TWO WERE UNNAMED UNTIL $26F3E READ THEM, and this note said
 * naming them was the writing walk's job. The reader settles it instead,
 * which is the cheaper half: $281B8 through $281FA emits one motion
 * object per triple and spends all three words doing it, so the triple
 * IS a sprite part. The attribute word takes `first & $7FF`, the x
 * stream takes `off_x + $18` scaled by 32, and the y stream takes
 * `off_y + $10` scaled by 32 with `first`'s bit 15 and its bits 11
 * through 13 laid into the low bits. So `first` is an 11-bit code with
 * three bits of something the hardware reads out of the y word and a
 * flip on top, and the other two are offsets from the record's own
 * position. Five of these per record, four or three walked depending on
 * the arm, stopping at a `first` of zero - which is exactly the one word
 * $264F6 clears. */
struct sis_sight_tri {
    uint16_t first SIS_BE;   /* +$0  the only word $264F6 clears */
    int16_t off_x SIS_BE;    /* +$2  added to $18 for the x stream */
    int16_t off_y SIS_BE;    /* +$4  added to $10 for the y stream */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_sight_tri) == 6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_sight_tri, off_y) == 4);

/* A STOP ON AN ACTOR'S PATH, in CELLS rather than pixels. $151AE and
 * $151BC compare the first two bytes against the actor's position
 * shifted down by 19, which is sixteen bits of fraction and three more,
 * so a cell is eight pixels.
 *
 * FOUR BYTES, FROM THE ARITHMETIC AND NOT FROM A COUNT. $15204 reads the
 * third byte, sign-extends it to a long and shifts it left by 2 before
 * adding the array's base, which is a stride of four and an index that
 * may go backwards. The fourth byte is read by nothing in $15148, so it
 * is reserved here rather than named.
 *
 * ALL THREE ARE SIGNED. Every read is an `ext.w` and the comparison is
 * against a signed cell, so a path may run through negative cells and
 * the step may point at an earlier entry.
 *
 * THE CHAINS ARE IN ROM AND THE REGION IS BOUNDED, which no code says
 * and the data does. $2257A holds six longs, one per level, each the
 * address of that level's actor-spawn list; those lists have eight-byte
 * entries whose middle long is a path's base and end at an $FFFF; and
 * every chain ends at an $FF $FF $FF $00. The last base any list names
 * is $226FA and sis_marbspawn begins at $22706, so the chains occupy
 * $2260A through $22705: 252 bytes, which is 63 stops exactly.
 *
 * READ AT A BREAKPOINT ON $15148, frame 2001 of the all-levels
 * recording, where actor 2 carried $00022642 in both +$4A and +$4E.
 * That chain is six stops long and its last `next` is 0, so it is a
 * LOOP: the actor walks it forever rather than stopping at an end. */
struct sis_waypoint {
    int8_t cell_x;   /* +$0 */
    int8_t cell_y;   /* +$1 */
    int8_t next;     /* +$2  entries from the array's base, not bytes */
    uint8_t res_03;  /* +$3 */
};

SIS_LAYOUT_ASSERT(sizeof(struct sis_waypoint) == 4);
SIS_LAYOUT_ASSERT(offsetof(struct sis_waypoint, next) == 2);

/* THE MARBLE'S NAVIGATION NODE, six bytes, which is a different record
 * from the actor waypoint above and not a wider version of it. Two
 * substituted routines read it and between them they fix every field:
 *
 * $15DB6 reads the first two bytes as a STOP, comparing each against a
 * position shifted right 19, which is the same tile index $253BC
 * records. $160AE reads one byte from +$2 onwards, chosen by an index
 * its caller passes, and uses it to select a node: four exits, so the
 * block is a graph and not a chain. The actor's own waypoint carries
 * ONE `next` in four bytes; this carries four in six.
 *
 * THE STRIDE IS THE SIZE OF THIS AND NOT A CONSTANT 6. $160AE reaches
 * node N as base plus `mulu.w #6`, which is this type's size, and
 * declaring it is what lets that multiply be written as an index. */
struct sis_spawn_node {
    int8_t cell_x;   /* +$0  node 0's is the spawn tile */
    int8_t cell_y;   /* +$1 */
    int8_t exit[4];  /* +$2..$5  entries from the array's base */
};

SIS_LAYOUT_ASSERT(sizeof(struct sis_spawn_node) == 6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_spawn_node, exit) == 2);

/* THE PREFIX EVERY MOVING THING SHARES, and a type rather than a note
 * because $264AA is handed records of three different types by its three
 * callers and reads the position out of all of them before it looks at
 * the mode that says which it has. Its $2655A reads +$C and +$10
 * unconditionally; everything type-specific happens in an arm below it.
 *
 * $18 BYTES AND NOT ONE MORE. All seven records in this file, and
 * sis_player_rec in players.h, declare these same twenty-four bytes
 * identically. At +$18 they stop agreeing on NAMES: the player, marble,
 * drive and actor records call it `status`, the acid record reserves it
 * along with $22 more, and the $07 and $0F groups reserve two bytes and
 * then name +$1A `mode`. The bytes are there in all eight, but a head
 * that claimed +$18 would be claiming a name that half of them do not
 * use, so it ends where the agreement ends.
 *
 * WHAT IT IS NOT IS A BASE CLASS. Nothing embeds it, because embedding
 * would rewrite every `rec->pos_x` in the tree as `rec->head.pos_x` and
 * buy nothing: the ROM has one pointer and a mode, not an inheritance
 * chain. A routine handed a record whose type its caller chose takes
 * this, and each arm casts to the record that arm has proven it holds.
 *
 * THE ASSERT PER RECORD IS WHAT MAKES THAT CAST SAFE, AND IT CAN FAIL.
 * Swapping pos_y and ground in any one record below leaves its size
 * assert green, leaves its pos_x assert green, and five of the seven
 * never assert `ground` at all, so today that edit is silent and would
 * feed $264AA a y where it wants a height. That is the edit
 * SIS_MOB_HEAD_AGREES catches. */
struct sis_mob_head {
    uint8_t res_00[0x0C];    /* +$00..$0B  the player names three fixed
                              * values here, vel_x, vel_y and a third
                              * cleared with them; the rest reserve them */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_mob_head) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mob_head, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mob_head, pos_y) == 0x10);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mob_head, ground) == 0x14);

/* Used once per record that shares it, below. sis_player_rec asserts it
 * at the foot of players.h, where that record is declared. */
#define SIS_MOB_HEAD_AGREES(T)                                            \
    SIS_LAYOUT_ASSERT(offsetof(struct T, pos_x)                               \
                  == offsetof(struct sis_mob_head, pos_x));               \
    SIS_LAYOUT_ASSERT(offsetof(struct T, pos_y)                               \
                  == offsetof(struct sis_mob_head, pos_y));               \
    SIS_LAYOUT_ASSERT(offsetof(struct T, ground)                              \
                  == offsetof(struct sis_mob_head, ground))

/* Type $02: the two marbles, $4009A4 on a $7C stride. $1B12A reads
 * nothing but the position triple; $15A12 spawns one and writes most of
 * what is named below.
 *
 * THE FIELDS THIS SHARES WITH A PLAYER SHARE THEIR OFFSETS, which the
 * two structs record separately rather than through a common tail: the
 * head covers +$0C through +$18 and is checked by SIS_MOB_HEAD_AGREES,
 * and everything past it agrees only as far as a routine has shown it
 * to. $15A12 clears +$1E, +$22, +$36, +$56, +$58 and +$67 on a marble
 * at the offsets players.h names on a player, which is six agreements
 * and not a proof that the rest of the record matches. */
struct sis_marble_rec {
    union sis_fixed vel_x;   /* +$00  $15B06 clears it as a long */
    union sis_fixed vel_y;   /* +$04  $15B02, with the above */
    /* +$08. THE FALL VELOCITY, and $182BA is the only writer: its
     * support_state 2 arm steps this down $6000 a call and pins it at
     * -$50000, which is a terminal speed and not a position clamp.
     * $15B06 clears it with the other two. */
    union sis_fixed vel_z;   /* +$08 */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    /* THE LIVENESS BYTE, read by $17CB8's second sweep at $17D5E. It
     * tests `tst.b` and skips the record on zero, exactly as it does for
     * a player at the same offset, which is what makes this the same
     * field and not a coincidence of layout. */
    uint8_t status;          /* +$18  $15B08 writes 1 on a spawn */
    uint8_t index;           /* +$19  $15B54 hands it to $18E6C */
    uint8_t mode;            /* +$1A  $15B12 writes $20 */
    uint8_t region;          /* +$1B  from the spawn entry's +$6 */
    /* +$1C. WHETHER $26F3E DRAWS THIS RECORD AT ALL: $27246 tests it
     * and skips the entire arm when it is clear, which is the same byte
     * at the same offset a slot carries for the same purpose. */
    uint8_t shadow;          /* +$1C */
    uint8_t res_1D;          /* +$1D */
    /* +$1E. THE SAME SCREEN TRAIL A PLAYER CARRIES, and the same
     * routine fills it: $15B4E hands this record to $1B9CC, which is
     * where a player's trail comes from too.
     *
     * $15A12 CLEARS THE FIRST TWO AND NOT THE THIRD. $15B1A and $15B1E
     * are the only two writes, so a freshly spawned marble starts with
     * trail[2] holding whatever the record held while it was dead. */
    union sis_screenpos trail[3]; /* +$1E..$29 */
    uint8_t res_2A[0x0C];    /* +$2A..$35 */
    /* +$36, AND $1BC88 IS WHY IT HAS A NAME. That routine walks
     * the two slots and these two records through ONE pointer and
     * reads this byte on whichever it was handed, so the field is
     * the same field a slot carries here.
     * Whether the marble is being held up by something. $1BFBE tests it
     * nonzero before a collision is allowed to squash the other record,
     * which is the same test and the same offset a slot's own
     * support_state carries. */
    uint8_t support_state;      /* +$36 */
    uint8_t res_37;          /* +$37 */
    /* +$38. FIVE TRIPLES AND NOT THREE: $15B36 steps by six and stops
     * at five, and 5 times 6 ends at $56 where the next named byte is.
     * The bird record carries three of these; the count is the array's,
     * not the triple's. */
    struct sis_sight_tri sight[5]; /* +$38..$55 */
    /* +$56, AND $1BC88 IS WHY IT HAS A NAME. That routine walks
     * the two slots and these two records through ONE pointer and
     * reads this byte on whichever it was handed, so the field is
     * the same field a slot carries here.
     * $1BF66 adds $14 to it on a stun, which is what a slot's drag
     * takes at the same offset. */
    uint8_t drag;      /* +$56 */
    uint8_t res_57;          /* +$57 */
    /* +$58, AND $1BC88 IS WHY IT HAS A NAME. That routine walks
     * the two slots and these two records through ONE pointer and
     * reads this byte on whichever it was handed, so the field is
     * the same field a slot carries here.
     * $1BCF8 bars a collision when it holds 10, reading it on whichever
     * of the four records was passed in. */
    uint8_t cls;      /* +$58 */
    uint8_t res_59;          /* +$59 */
    /* +$5A AND +$62, THE TWO SCRIPT POINTERS, AT THE SLOT'S OFFSETS.
     * $27298 and $272E8 reach both as `movea.l ($xx,A5),A0` then
     * `move.l (A0),-(SP)`, so each holds a pointer TO a frame address
     * exactly as a slot's pair does. The whole tail from +$56 to +$67 is
     * the slot's tail, which is what $1BC88 walking both record kinds
     * through one pointer already said about the bytes between. */
    const struct sis_frame *const *script_5A SIS_BE; /* +$5A */
    uint8_t res_5E[4];       /* +$5E..$61 */
    const struct sis_frame *const *anim_aux SIS_BE; /* +$62 */
    uint8_t res_66;          /* +$66 */
    /* +$67. THE GATE ON anim_aux, and the last of the four fields this
     * record shares with a slot: $272E0 draws the auxiliary script only
     * when this is set. $15A12 clears it on a spawn. */
    uint8_t effect_on;       /* +$67 */
    /* +$68. THE SPEED THE STEERING SCALES BY, a 16.16 value $183C0
     * reads as a long and shifts right eight into a word. $183B8 writes
     * $10000 whenever the octagonal distance to the target falls under
     * $40, which is a floor on the approach and not a reset: a marble
     * that has nearly arrived gets a speed of one. */
    union sis_fixed speed;   /* +$68 */
    int16_t unk_6c SIS_BE;   /* +$6C  $15AFA writes -1 */
    /* +$6E and +$72. THE SAME POINTER STORED TWICE, into the waypoint
     * list the spawn entry named. $15A78 and $15A7E are both `move.l`,
     * so each is four bytes and not the flag bytes a player carries
     * here. $15A78 and $15A7E write both and read +$72 once, to compare
     * it against one particular list.
     *
     * $160AE SETTLES WHICH IS WHICH, and it is the only routine that
     * does: it reads +$6E, takes a byte from inside the node it points
     * at, and rewrites +$6E as +$72 plus six times that byte. So +$6E
     * is a CURSOR and +$72 the BASE of a list of six-byte nodes, whose
     * first two bytes $15DB6 reads as a stop coordinate and whose next
     * four are link indices. */
    /* REAL POINTERS, as the actor record's two are and for the same
     * reason: the four node graphs are carried, so these cannot hold a
     * cartridge address and stay ours. Four big-endian bytes on the
     * 68010, so the layout below is Atari's unchanged. */
    const struct sis_spawn_node *path SIS_BE;       /* +$6E */
    const struct sis_spawn_node *path_start SIS_BE; /* +$72 */
    int16_t bound_lo SIS_BE;  /* +$76  the entry's first region byte */
    int16_t bound_hi SIS_BE;  /* +$78  its second */
    /* +$7A. WHICH RECORD THIS ONE STEERS TOWARDS, as an index into the
     * extent tables read as one flat array: $182E0 shifts it left two
     * and $182E8 takes the long at sis_extab_t1 plus that, so 0 and 1
     * are the player slots, 2 and 3 the marbles, and the actors and
     * drives follow. sis_actor_rec's +$56 is the same index and
     * $14A80 reads it the same way. */
    int16_t target SIS_BE;   /* +$7A */
} SIS_BE_STRUCT;

#if __SIZEOF_POINTER__ == 4 /* the board, where Atari's layout holds */
SIS_LAYOUT_ASSERT(sizeof(struct sis_marble_rec) == 0x7C);
#endif
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, ground) == 0x14);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, region) == 0x1B);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, trail) == 0x1E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, sight) == 0x38);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, effect_on) == 0x67);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, shadow) == 0x1C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, script_5A) == 0x5A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, anim_aux) == 0x62);
#if __SIZEOF_POINTER__ == 4 /* the board, where Atari's layout holds */
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, path) == 0x6E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, path_start) == 0x72);
#endif
#if __SIZEOF_POINTER__ == 4
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, bound_lo) == 0x76);
SIS_LAYOUT_ASSERT(offsetof(struct sis_marble_rec, bound_hi) == 0x78);
#endif
SIS_MOB_HEAD_AGREES(sis_marble_rec);

/* THE DRAW REQUEST'S RECORD, two longs, which $13456 and $13FB6 both
 * reach with `movea.l` off one of the three draw globals. $13334 posts
 * one from a drive record's +$3E, $1344C consumes it and $13FB0 reads
 * the frame last drawn, so the same two longs are what sis_draw_frame
 * and sis_drawn_frame point AT. project-sisyphus-vmdr wants this type
 * before those three cells can become declared C variables.
 *
 * `block` IS THE STRIP, AND ITS HEADER IS TWO BYTES, not two words:
 * $13490 reads the width with `move.b (A2),D3b` and the span with
 * `move.b (A5),D4b` where A5 is A2 + 1, then `addq.l #2,A2` puts the
 * image words at +$02. Reading the pair as one word sees $0221 where
 * the ROM sees 2 and $21, which is the divergence
 * project-sisyphus-y30z was opened for.
 *
 * `tail` IS AN INDEX, A COUNT, THEN THE WORDS, copied into sis_rlinks
 * at the index once the strip is painted: $13620 takes the index word
 * and doubles it, $13630 takes the count, and $13636 copies with
 * `move.w (A2)+,(A4)+`. A null tail means no copy, not an empty one -
 * $1361A tests the long before reading either header word.
 *
 * Byte pairs rather than `sis_ptr` because this struct carries no
 * scalar_storage_order, the same reason struct sis_level_header
 * spells all of its pointers out.
 *
 * NOT `struct sis_frame`, WHICH IS TAKEN: project-sisyphus-vmdr asks
 * for that name, but mobrec.h:59 already spends it on the ANIMATION
 * frame, the record with the position bases and the part list that
 * $1A8D2 walks. Two unrelated things both called a frame is what the
 * ROM's own naming leaves behind; `drawreq` says which one this is. */
struct sis_drawreq {
    uint8_t block[4];       /* +$00 -> width byte, span byte, words */
    uint8_t tail[4];        /* +$04 -> index word, count word, words */
};

SIS_LAYOUT_ASSERT(offsetof(struct sis_drawreq, tail) == 0x04);
SIS_LAYOUT_ASSERT(sizeof(struct sis_drawreq) == 0x08);

/* THE $FFFFFFFF THAT ENDS A DRAWREQ TABLE. It is one long and not a
 * row, so a table of seven rows is sixty bytes and not fifty-six: the
 * walker steps four bytes at a time and stops on this, which is why the
 * carried tables are flat pointer arrays rather than arrays of struct
 * sis_drawreq. That struct stays for reading ATARI's copy, where the
 * fields are byte quads because a host reads those bytes big-endian. */
#define SIS_DRAWREQ_END ((const uint8_t *)0xFFFFFFFFUL)

/* Types $03, $05, $06, $0A, $0B, $0C and $0D: the drive records,
 * $400A9C on a $56 stride, twenty-five of them. SEVEN KINDS SHARE ONE
 * ARRAY, which is why the kind byte and not the array decides the box:
 * $1B12A's switch picks the z offset and height per kind and reads the
 * same frame cursor at +$3E for all of them. */
struct sis_drive_rec {
    /* THE VELOCITY PAIR, AND $12896 IS WHAT NAMES IT. Its opcode $0E
     * takes two words from the script into +$00 and +$04, each shifted
     * left by 8 so a script's unit is a 256th of a pixel, and its opcode
     * $10 adds the two to the position triple below. Two reads and two
     * writes at the same two offsets, in one routine, which is more than
     * the twelve-byte run this replaced said about any of them. */
    union sis_fixed vel_x;   /* +$00 */
    union sis_fixed vel_y;   /* +$04 */
    uint8_t res_08[4];       /* +$08..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t status;          /* +$18 */
    /* +$19. THE INDEX WITHIN THIS ARRAY, as in the other five records
     * of the family, and it was res_19 until $10392 named it: that
     * routine's sixth pass stamps the record's own subscript here, the
     * same write it makes into the other five arrays at the same
     * offset. Both readers already treated it as an index without
     * being able to say so - sis_drive_free hands it to
     * sis_mob_remove and $13334's script call sign-extends it. */
    uint8_t index;           /* +$19 */
    uint8_t mode;            /* +$1A */
    /* THE SPAWN ATTRIBUTE, AND IT PAIRS WITH THE PLAYER'S. $13A3A
     * compares this byte against sis_player_rec's region at the same
     * +$1B, which is how a drive record is matched to the marble that
     * woke it. $13A60 then reads it AGAIN as the sound table's index,
     * signed: see sis_classcue in romdata.h for what that index reaches. */
    uint8_t region;      /* +$1B */
    /* MODE 0'S COUNTDOWN, in frames, and $12896's opcode 3 is what sets
     * it: $12ABE writes a word from the script and $13068's mode 0 arm
     * decrements it, running the script again when it reaches zero. A
     * WORD, from both of those being `move.w`, which is why the run this
     * replaced could not hold three separate flag bytes. */
    int16_t delay SIS_BE;    /* +$1C */
    /* HOW THE RECORD IS DRAWN, and four routines read it rather than
     * one. A zero is an ordinary motion object: $12896's opcode 0 hands
     * it to $18E6C and $12F44's kill hands it to $18F46. A ONE is drawn
     * through the single-record pair at $400970 and $400974 instead:
     * $12896 skips the registration and calls $13334 directly, $12F44
     * skips the removal, and $13068's tail skips its own publish. $13334
     * takes a TWO as both, writing that pair and then going on to the
     * projection. */
    uint8_t draw_as;         /* +$1E */
    /* THE FLAVOR, the byte that picks a script. $13A40 and $13A50 test
     * it against $0B and $0D and write script_pc below from it, which is
     * where sis_script_scr0b and sis_script_scr0d get their names. */
    uint8_t flavor;          /* +$1F */
    /* THE TWO PACING PAIRS, one per mode, and $13068 reads them the same
     * way: a tick that counts up and a rate the script set. Mode 1 holds
     * +$20 against +$21 at $130FA and mode 2 holds +$22 against +$23 at
     * $13156, and each zeroes its own tick and runs the script on. A
     * RATE OF ZERO NEVER MATURES, the tick not being bumped at all, so
     * the record sits in that mode until something else moves it. */
    uint8_t move_tick;       /* +$20  mode 1's, $12A4C clears it */
    uint8_t move_rate;       /* +$21  $12A40 writes it from the script */
    uint8_t anim_tick;       /* +$22  mode 2's, $12AA6 clears it */
    uint8_t anim_rate;       /* +$23  $12A9A writes it */
    /* THE SCRIPT'S TWO LOOP COUNTERS, each with a top below: opcode 4
     * loads +$24 and parks the cursor at +$2A, opcode 5 counts it down
     * and jumps back while it is not zero, and opcodes 6 and 7 do the
     * same with +$25 and +$2E. A ZERO COUNT LOOPS FOREVER, $12B86
     * testing before it decrements, which is how a script spins.
     *
     * +$25 IS REUSED BY FLAVOR 6 as its own progress count: $13068's
     * mode 2 arm bumps it for that flavor and raises sis_ram_75e at $1E,
     * and $13334 hands it to $1D06A. A flavor-6 script using opcode 6
     * would be writing over that, which is a thing Atari's scripts do
     * not do rather than a thing the record prevents. */
    uint8_t loop_n;          /* +$24 */
    uint8_t loop2_n;         /* +$25 */
    /* +$26 AND +$28, WRITTEN ONLY BY THE draw_as 1 ARM of opcode 0:
     * $1296C and $12978 take two words from the script into them.
     *
     * $1344C READS BOTH, which this entry used to say was "not
     * established here". They are the placement of the strip that the
     * draw request paints: $134F6 takes +$26 as a word, doubles it and
     * adds it to $A00000, so it is a COLUMN in playfield words, and
     * $134B4 subtracts +$28 from the shifted scroll delta before the
     * row window is clamped, so it is a ROW OFFSET that slides the
     * strip against the scroll. Both are signed and both are read at
     * word width. */
    int16_t draw_col SIS_BE;   /* +$26 */
    int16_t draw_rowoff SIS_BE; /* +$28 */
    sis_ptr loop_at SIS_BE;  /* +$2A  opcode 4's top */
    sis_ptr loop2_at SIS_BE; /* +$2E  opcode 6's top */
    /* WHERE A CALL RETURNS TO, and opcode $11 parks a RETRY here rather
     * than a return: $12C84 stores the cursor less two, so the opcode
     * that suspended the script is the one that runs again. */
    sis_ptr script_ret SIS_BE; /* +$32 */
    /* THE SCRIPT CURSOR, a ROM pointer and not the frame cursor at +$3E:
     * $13A48 and $13A58 store a script address here with `move.l`, while
     * anim below holds a frame POINTER TABLE. Two pointers, eight bytes
     * apart, reached by different readers. */
    /* +$36 CONFIRMED ON THE BOARD AND NOT ONLY FROM $13966. A write-watch
     * on record 0's copy at $400AD2 across the playthrough shows $13180
     * storing $0001DE9E there and $128A4 walking the low word upward two
     * at a time, which is an interpreter advancing a cursor through
     * words. $13966's own two stores are a different planter and fire in
     * none of those 9,000 frames. */
    sis_ptr script_pc SIS_BE; /* +$36  const uint16_t * */
    /* WHERE A PARKED SCRIPT RESUMES. $12F44's sub-op 0 stores its third
     * argument here and puts the record in mode 3; $13068's mode 3 arm
     * loads it straight back into script_pc and runs it. */
    sis_ptr script_park SIS_BE; /* +$3A */
    const struct sis_frame *const *anim SIS_BE;     /* +$3E  struct sis_frame ** */
    /* WHAT WAS DRAWN LAST. $13334 ends by copying anim here, so the two
     * differ exactly while a frame has been chosen and not yet
     * published; opcode 0 seeds it with the rest table at $20C14. */
    const struct sis_frame *const *anim_shown SIS_BE; /* +$42 */
    /* THE TWO SEQUENCES A SCRIPT SWITCHES BETWEEN, loaded by opcodes $0C
     * and $0D and selected by the two that start a mode: opcode 2 points
     * anim at +$46 and opcode 1 at +$4A. Each loader also points anim at
     * what it loaded, so a switch takes effect on the frame it is read.
     */
    const struct sis_frame *const *anim_a SIS_BE;   /* +$46  opcode $0C's */
    const struct sis_frame *const *anim_b SIS_BE;   /* +$4A  opcode $0D's */
    /* WHERE THE RECORD IS ON SCREEN, the same packed pair a player's
     * trail carries: $13334 builds it at $13406 as the column in the
     * high word and the row in the low. Opcode 0 seeds a flavor-3
     * record's with -$200, which is off screen in both halves. */
    union sis_screenpos screen; /* +$4E */
    /* +$52 AND +$54 CARRY TWO UNRELATED THINGS, which is why they keep
     * these names instead of being named for either.
     *
     * OPCODE 0 WRITES THEM ONLY FOR FLAVOR 6: $129BC tests +$1F against
     * 6, then $129C6 clears the first and $129CA puts $500 in the
     * second. $500 is not a position in any units the other writer uses.
     *
     * $12DFA WRITES THEM AS A BAND for whatever it spawns, copying the
     * two signed bytes of the struct sis_spawn_rec it planted from, and
     * its retire sweep reads them back to decide which records the
     * scroll has left behind. That is what reads them, which this
     * comment used to say was unestablished.
     *
     * AND THE SWEEP DOES NOT CHECK THE FLAVOR, so a flavor-6 record's
     * (0, $500) is read as a band like any other. It survives the
     * $500 test, which no sign-extended byte can equal, and is retired
     * only when the old position is 0 and the new one is negative. That
     * is Atari's behavior and the port reproduces it by reading the
     * same two fields the same way. */
    int16_t unk_52 SIS_BE;   /* +$52 */
    int16_t unk_54 SIS_BE;   /* +$54 */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_drive_rec) == 0x56);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, anim) == 0x3E);
/* EACH OF THE FIVE, because they were split out of one reserved run and
 * a miscounted filler moves the ones after it while leaving the ones
 * before correct. script_pc is the one to watch: it sits eight bytes
 * before anim, and an res_20 of $15 or $17 would put it where nothing
 * else asserts. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, index) == 0x19);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, mode) == 0x1A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, region) == 0x1B);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, flavor) == 0x1F);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, script_pc) == 0x36);
/* AND EACH FIELD $12896 SPLIT OUT OF res_20 AND res_42, for the same
 * reason: twenty bytes of those two runs became fourteen fields, and a
 * width wrong anywhere in the middle moves everything after it while the
 * size assert above still passes. The pacing pair, the loop pair, both
 * loop tops and all four pointers are each named at an address the ROM
 * writes absolutely, so each of these is a second reference agreeing
 * with the field above it rather than a restatement of it. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, delay) == 0x1C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, draw_as) == 0x1E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, move_tick) == 0x20);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, anim_rate) == 0x23);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, loop_n) == 0x24);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, loop2_n) == 0x25);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, draw_col) == 0x26);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, loop_at) == 0x2A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, loop2_at) == 0x2E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, script_ret) == 0x32);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, script_park) == 0x3A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, anim_shown) == 0x42);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, anim_a) == 0x46);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, anim_b) == 0x4A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, screen) == 0x4E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drive_rec, unk_54) == 0x54);
SIS_MOB_HEAD_AGREES(sis_drive_rec);

/* Type $04: the four marble munchers, $401302 on a $60 stride. */
struct sis_actor_rec {
    union sis_fixed vel_x;   /* +$00  $149CA folds it into pos_x */
    union sis_fixed vel_y;   /* +$04 */
    uint8_t res_08[4];       /* +$08..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t status;          /* +$18  $17D9E's third sweep skips on zero */
    uint8_t index;           /* +$19 */
    uint8_t mode;            /* +$1A  $14A0A dispatches on it */
    uint8_t region;          /* +$1B  matched against the target's */
    /* +$1C AND +$20, THE VELOCITY THE RECORD WAS CARRYING WHEN IT WAS
     * CAUGHT, kept because its own is about to be destroyed. $14FCC
     * reads a long from the record that made contact and $14FCE and
     * $14FD0 write it to BOTH the actor's vel_x and here, the pair at
     * $14FD8 and $14FDC doing the same for y. The two stores are
     * adjacent and the backup takes the same long as the live field, so
     * this is a copy and not a difference.
     *
     * IT IS WRITTEN AT THE ONE PLACE THAT SETS MODE 2 ($14FBE, six
     * bytes earlier) AND READ AT THE ONE PLACE THAT HANDLES MODE 4
     * ($155C2), which mode 2 is the only way into. By the time it is
     * read the live velocity has been damped to zero by $25E7C, which
     * touches +$00 and +$04 only: this pair is then the only surviving
     * record of which way the record was knocked, and $15460 collapses
     * it to one of four sequences by the sign of whichever component
     * has the larger magnitude.
     *
     * SO ANY WINDOW WITHOUT A CATCH IN IT IS VACUOUS HERE. The fields
     * are neither written nor read the rest of the time, and the writer
     * is gated on the level besides. */
    union sis_fixed catch_vel_x; /* +$1C */
    union sis_fixed catch_vel_y; /* +$20 */
    /* +$24 AND +$25 PACE THE SEQUENCE, the pair $25FC2 spells +$5F and
     * +$60 on a player: $14976 adds one to the first and $1497E steps
     * when the second is no longer greater. */
    uint8_t tick;            /* +$24 */
    uint8_t rate;            /* +$25 */
    /* +$26. HOW MANY ENTRIES A STEP MOVES, SIGNED and scaled by four:
     * $1498A sign-extends it and $14992 shifts left two. Zero is a step
     * that lands back where it was, which is one of the two ways to
     * rewind. */
    int8_t step;             /* +$26 */
    /* +$27. The chase's own phase, counted up once a frame while the
     * mode allows it: $14A28 opens the chase on 6 through $25 and
     * $14A58 uses it, less 6, to index sis_acthop. */
    uint8_t phase;           /* +$27 */
    /* +$28, THE PROJECTED SCREEN POSITION, and the same packing the
     * player's trail carries: $1512E builds `(col << 16) | (row &
     * $FFFF)` and $15130 stores the whole thing as one long, which is
     * what union sis_screenpos is. $150D0 writes it immediately before
     * handing the record to the sight builder.
     *
     * IT FITS res_19'S TAIL EXACTLY: $19 plus $0F reaches $28, and four
     * bytes from there end at $2C where the triples begin. */
    union sis_screenpos screen; /* +$28 */
    /* +$2C, FIVE OF THEM, WHICH IS WHAT MODE 2 CLEARS. $264E0 points
     * the cursor here and $264D4 sets the count to 5. */
    struct sis_sight_tri sight[5]; /* +$2C..$49 */
    /* +$4A AND +$4E, A PATH AND A CURSOR ON IT. $151AA follows +$4E to
     * compare the FIRST stop against the actor's cell and $15204 and
     * $1524E both compute the next cursor as `+$4E + next * 4`, so +$4E
     * is the array's base and +$4A is where the actor is up to.
     *
     * THE CURSOR IS NEVER ADVANCED BY ONE. Every step goes through the
     * stop's own `next` byte, which is what makes the path a chain
     * rather than a list, and is why the two fields cannot be read as a
     * pointer and a count. */
    /* REAL POINTERS, WHICH IS WHAT ATARI DECLARED. On the 68010 a
     * pointer is four big-endian bytes, so these two members compile to
     * exactly the longs the record holds and the layout below is
     * unchanged. The note at membus.h's sis_ptr explains why the other
     * record pointers are not written this way; these two can be,
     * because what they point at is carried data with a C type, so a
     * real pointer is both the original declaration and the only way
     * the chains stop being addresses into Atari's ROM. */
    const struct sis_waypoint *path_at SIS_BE; /* +$4A */
    const struct sis_waypoint *path SIS_BE;    /* +$4E  the first stop */
    /* +$52 AND +$54, THE SPAWN BAND THIS RECORD CAME IN ON, copied from
     * the list entry at $14C7E and $14C86 and read back by $14D8C's
     * removal sweep. TWO WORDS FROM TWO SIGNED BYTES: the entry's bytes
     * are sign-extended on the way in, so a band above $7F is stored as
     * a negative word and compares as one. */
    int16_t band_lo SIS_BE;   /* +$52 */
    int16_t band_hi SIS_BE;   /* +$54 */
    /* +$56. WHICH RECORD THIS ONE CHASES, as a WORD index into
     * sis_extab_t1: $14A72 reads it with `move.w` and $14A78 scales by
     * four. A byte here would read the wrong half. */
    int16_t target SIS_BE;   /* +$56 */
    const struct sis_frame *const *anim SIS_BE;     /* +$58  struct sis_frame ** */
    /* +$5C. WHERE THE SEQUENCE REWINDS TO, and also the second of the
     * two rewind tests: $149A8 compares the advanced pointer against it
     * and $149AE stores it back. */
    const struct sis_frame *const *anim_home SIS_BE; /* +$5C */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, screen) == 0x28);
#if __SIZEOF_POINTER__ == 4
SIS_LAYOUT_ASSERT(sizeof(struct sis_actor_rec) == 0x60);
#endif
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, catch_vel_x) == 0x1C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, catch_vel_y) == 0x20);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, tick) == 0x24);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, phase) == 0x27);
/* WHEREVER A POINTER IS FOUR BYTES, which is the board and not the
 * 64-bit host: the two chain members above are real pointers, so every
 * offset from +$4A down is Atari's only where they are the width Atari
 * compiled them to. __SIZEOF_POINTER__ is the exact condition and not a
 * stand-in for it, which matters because clang-tidy parses this header
 * with -D__m68k__ and a 64-bit pointer. */
#if __SIZEOF_POINTER__ == 4
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, path_at) == 0x4A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, path) == 0x4E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, target) == 0x56);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, anim) == 0x58);
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, anim_home) == 0x5C);
#endif
SIS_LAYOUT_ASSERT(offsetof(struct sis_actor_rec, sight) == 0x2C);
SIS_MOB_HEAD_AGREES(sis_actor_rec);

/* Type $0E: the seven acid pools, $401482 on a $42 stride. */
/* THE ACID POOL'S NODE, FOUR BYTES AND NOT SIX. $1D1EC reads the tile
 * at +$0 and +$1 and takes +$2 as an INDEX, advancing the cursor to the
 * list head plus that times four, which is what fixes the stride. The
 * level 6 blocks read `30 28 01 00 / 2f 27 02 00`, so +$3 is unused
 * padding and +$2 counts 1, 2, 3 up the list.
 *
 * ALL THREE ARE SIGNED, which old-ports/records.h had wrong: it spelled
 * every one uint8_t. $1D208 and $1D214 each `ext.w` the byte before
 * comparing it against a tile coordinate that $1D1F8 produced with an
 * ARITHMETIC shift, and $1D226 `ext.w` then `ext.l` the index before
 * scaling it, so a negative index backs the cursor UP the list.
 * diff_1d1ec has carried the evidence all along without the type
 * agreeing: its r0 passes $AC for y, which the ROM reads as -84, and
 * its r2 passes $FE for the index and asserts the cursor moves eight
 * bytes backward. */
struct sis_acid_node {
    int8_t x;               /* +$0  node 0's is the spawn tile */
    int8_t y;               /* +$1 */
    int8_t next;            /* +$2  index, scaled by 4 */
    uint8_t pad;            /* +$3 */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_acid_node) == 0x4);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_node, next) == 0x2);

struct sis_acid_rec {
    /* +$00 AND +$04, AND THE HEAD'S COMMENT SAYS ONLY THE PLAYER NAMES
     * THESE. The acid pool names them too, because $1725A reads both as
     * longs and folds them into the position when the animation wraps:
     * $1729C adds +$00 into pos_x and $172A2 adds +$04 into pos_y. A
     * pool that drifts as it animates does it from here. +$08 stays
     * reserved - the marble calls it vel_z and nothing in this family
     * reads the acid record's. */
    union sis_fixed vel_x;   /* +$00 */
    union sis_fixed vel_y;   /* +$04 */
    uint8_t res_08[4];       /* +$08..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    /* +$18. ZERO IS IDLE, which $17612 tests before it looks at a
     * pool's box at all. The comment at the head of this file said the
     * acid record RESERVES this byte, from when nothing here read it. */
    uint8_t status;          /* +$18 */
    /* +$19. The index within this array, as in every other record of
     * the family: $176A4 copies it into the marble's cls, which is how
     * the marble knows WHICH pool it fell in. */
    uint8_t index;           /* +$19 */
    uint8_t res_1A;          /* +$1A */
    /* +$1B, THE POOL'S REGION, the same field a player record carries at
     * its own +$1B. $17346 writes it from the spawn entry's +$6 and
     * $1D32C compares it against every live player's, so the two
     * records' +$1B are one namespace. */
    uint8_t region;          /* +$1B */
    uint8_t res_1C[8];       /* +$1C..$23 */
    /* +$24. THE FRAME COUNTER $1725A TICKS, bumped at $17268 and
     * compared against +$25 below; reaching it clears this byte and
     * advances the animation. */
    uint8_t tick;            /* +$24 */
    /* +$25, THE TICK LIMIT, and it is no longer provisional. This said
     * no reader had been found and that $1C was as likely a frame count
     * as a state. Both ends are known now:
     *
     * $1725A READS IT as the number of ticks between animation frames,
     * comparing it against the counter above and advancing the cursor
     * when the counter catches up.
     *
     * $1D316 WRITES 2 and $1D33A writes 1, the second only when a live
     * player shares this pool's region AND that region is 6. So the
     * value this field normally holds is 1 or 2 and nothing else, which
     * is what makes $1725A's clamp of anything ABOVE 2 down to 1 read
     * as a guard rather than arithmetic: the only writer that can put a
     * bigger number here is $176AA's $1C, so the clamp fires once after
     * the marble lands and the pool is back to 1 from the next tick on. */
    uint8_t anim_limit;      /* +$25 */
    uint8_t res_26[2];       /* +$26..$27 */
    /* +$28, THE PROJECTED POSITION, at the offset the muncher records
     * carry it and read only by $26F3E: $27CEC bounds the row at +$2A
     * against -$30 and $120, which is the widest bound any arm uses,
     * and draws from the column at +$28. */
    union sis_screenpos screen; /* +$28..$2B */
    /* +$2C AND +$30, A CURSOR AND THE HEAD IT INDEXES FROM, the same
     * arrangement this record carries again at +$3A and +$3E for the
     * animation. $1D1EC compares the pool's tile against the node under
     * the cursor and on a match sets the cursor to +$30 plus the node's
     * third byte times four; $17346 writes BOTH with the list's address
     * when it spawns a pool, so they start equal. */
    const struct sis_acid_node *path SIS_BE;       /* +$2C */
    const struct sis_acid_node *path_start SIS_BE; /* +$30 */
    /* +$34 AND +$36, THE BAND THIS POOL WAS SPAWNED FOR, copied from
     * the spawn entry's two span bytes and sign extended to words.
     * $17346 writes both when it spawns the pool and its own sweep is
     * the only reader: a crossing that STARTS on one of these bounds
     * and moves outside it retires the record. Words and not the
     * entry's bytes, because both the write and the compares are
     * `move.w` and `cmp.w` - the sign extension is what makes a
     * negative bound compare right. */
    int16_t band_lo;         /* +$34 */
    int16_t band_hi;         /* +$36 */
    uint8_t res_38[2];       /* +$38..$39 */
    const struct sis_frame *const *anim SIS_BE;     /* +$3A  struct sis_frame ** */
    /* +$3E. WHERE anim RESTARTS. $17296 copies this into +$3A when the
     * advanced entry is the $FFFFFFFF terminator, so the pair is a
     * cursor and the head it loops back to - the same arrangement
     * sis_marble_rec carries at +$6E and +$72. */
    const struct sis_frame *const *anim_start SIS_BE; /* +$3E */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, index) == 0x19);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, vel_x) == 0x00);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, vel_y) == 0x04);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, tick) == 0x24);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, region) == 0x1B);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, anim_limit) == 0x25);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, screen) == 0x28);
/* THE CURSOR PAIR IS TWO REAL POINTERS, so every offset at or past +$2C
 * holds on the board and not under a 64-bit host: see the note on
 * sis_actor_rec. */
#if __SIZEOF_POINTER__ == 4
SIS_LAYOUT_ASSERT(sizeof(struct sis_acid_rec) == 0x42);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, anim_start) == 0x3E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, path) == 0x2C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, path_start) == 0x30);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, anim) == 0x3A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, band_lo) == 0x34);
SIS_LAYOUT_ASSERT(offsetof(struct sis_acid_rec, band_hi) == 0x36);
#endif
SIS_MOB_HEAD_AGREES(sis_acid_rec);

/* Types $07, $08 and $09: nine records at $401890 on a $28 stride,
 * LEVEL 5'S SQUASHABLE CREATURES, three of each kind. $18FFA seeds all
 * nine at once and $1924E squashes one for three seconds of clock;
 * docs/record-format.md carries the reading.
 *
 * +$25 IS THE KIND and +$00 and +$04 the two velocities, which is what
 * the reserved runs here hold: $18FFA writes 7, 8 or 9 into +$25 by
 * index, and $1912C folds +$00 into pos_x and +$04 into pos_y.
 *
 * THE BYTE AT +$1A PICKS THE HEIGHT, and it is compared against 2 at
 * $1B33E: a 2 puts the box eight below the ground with no height, and
 * anything else puts it at the ground six tall. A 2 is also what a
 * squashed one holds, so the flattened box and the splat are one
 * state. */
struct sis_mini_rec {
    union sis_fixed vel_x;   /* +$00 */
    union sis_fixed vel_y;   /* +$04 */
    uint8_t res_08[4];       /* +$08..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t status;          /* +$18  live, as in every record here */
    /* +$19. The index within this array, as in the rest of the family.
     * It was reserved until $190EE landed: that teardown hands it to
     * $18F46 with the kind beside it, which is the pair that names one
     * motion object. */
    uint8_t index;           /* +$19 */
    uint8_t mode;            /* +$1A */
    /* +$1B, STEPS SINCE THE LAST ANIMATION ADVANCE, and only a kind 7
     * uses it: $191EE counts it up on each step that record takes and
     * $19202 clears it at four, which is what paces a Muncher's walk
     * cycle against its movement. $190A8 clears it on a spawn. */
    uint8_t steps;           /* +$1B */
    const struct sis_frame *const *anim SIS_BE;     /* +$1C  struct sis_frame ** */
    /* +$20, THE PROJECTED SCREEN POSITION, as in the bird record beside
     * it and the actor record at +$28. $199D6 assembles the column into
     * the high word and the row into the low and writes the pair with
     * one `move.l`. It was res_20 while nothing here read it. */
    union sis_screenpos screen; /* +$20 */
    /* +$24, THE FRAME COUNTER THE TICKER PACES ITSELF WITH. $1918C
     * counts it up on every live record and $191B2 clears it once it
     * reaches the threshold the mode sets: 1 in mode 1 and 3 otherwise,
     * so a chasing mini moves three times as often. */
    uint8_t tick;            /* +$24 */
    uint8_t kind;            /* +$25  7, 8 or 9 */
    uint8_t facing;          /* +$26  0 to 15 around the compass, $10 stopped */
    uint8_t res_27;          /* +$27 */
} SIS_BE_STRUCT;

/* +$00 AND +$04 ARE THE VELOCITY PAIR, AND THE BOARD IS WHAT SAYS SO
 * rather than the family's field order. Over ten frames of the
 * all-levels recording from frame 9440, record 0's pos_x advanced by
 * exactly twice the long at +$00 ($6200 each) and its pos_y by exactly
 * twice the long at +$04 (-$ECC0 each): the mover ran twice in those
 * ten frames and each application lands on its own axis. An earlier
 * reading had these as an opaque head of twelve bytes, which is how
 * $1960E came to clear two of them through a byte array.
 *
 * $1953E reads only the WHOLE words, which is a difference a slow
 * creature can see: a velocity of $00001234 moves it and still picks
 * the standing frame. */
SIS_LAYOUT_ASSERT(sizeof(struct sis_mini_rec) == 0x28);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, vel_y) == 0x04);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, mode) == 0x1A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, anim) == 0x1C);
/* +$18 AND +$25 ARE NAMED FROM TWO READERS EACH, which is why they are
 * named at all: $1912C and $1924E both test +$18 for live and both
 * branch on +$25 against a kind, and $18FFA writes that kind by index.
 * The asserts are here because the two sit on either side of `anim` and
 * a field added between them would move one without moving the other. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, index) == 0x19);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, screen) == 0x20);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, steps) == 0x1B);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, tick) == 0x24);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, kind) == 0x25);
/* +$26 IS THE HEADING, from $19976, which sign-extends it, doubles it
 * and indexes two 16-word tables with it. $1969A and $198BC both test
 * it against $10 before anything else, and both mask it to $0F when
 * they turn, so the sixteen headings and that one marker are the whole
 * range it takes. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_mini_rec, facing) == 0x26);
SIS_MOB_HEAD_AGREES(sis_mini_rec);

/* Type $0F: ten records at $4019F8 on a $38 stride, LEVEL 5'S BIRDS.
 * $19A40 launches them from five perches and birds.c carries the reading.
 * Same +$1A test as the type $07 group above, and NO FRAME: both arms
 * use fixed numbers, so this type reaches no sprite at all. */
struct sis_bird_rec {
    uint8_t res_00[4];       /* +$00..$03 */
    /* +$04. THE FAMILY'S vel_y, and $19B4C writes -4.0 into it on a
     * spawn, so the record starts moving up the screen at once. Named
     * here and not at +$00 because only this one has a reader. */
    union sis_fixed vel_y;   /* +$04 */
    uint8_t res_08[4];       /* +$08..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    /* +$18. ONE IS LIVE AND $19A40 TESTS FOR EXACTLY ONE, not for
     * nonzero: $19A66 and $19AD6 are both `cmpi.b #1`, so a record
     * holding any other value counts as free and gets overwritten. */
    uint8_t status;          /* +$18 */
    uint8_t index;           /* +$19  as in the rest of the family */
    uint8_t mode;            /* +$1A */
    uint8_t unk_1b;          /* +$1B  $19B3A clears it on a spawn */
    const struct sis_frame *const *anim SIS_BE;     /* +$1C  $19B44 writes $224CA here */
    /* +$20, THE PROJECTED SCREEN POSITION, as in the actor record at
     * +$28: $19EA2 writes the column and the row as two words and
     * $26600 reads the pair back with one `lea $20(a1),a0`. It was
     * res_20 while nothing here read it.
     *
     * IT CREDITED $199D6 UNTIL $199D6 WAS PORTED. That routine computes
     * the same projection, but its only two call sites, $190B6 and
     * $19232, both walk sis_minirec, which is the array ENDING where
     * this one begins. The bird's own writer is $19EA2. */
    union sis_screenpos screen; /* +$20 */
    uint8_t unk_24;          /* +$24  $19B36 clears it on a spawn */
    uint8_t unk_25;          /* +$25  $19B3E writes 8 on a spawn */
    /* +$26, AND ONLY THREE. $264E8 points the cursor here for every
     * mode above 2 and $264EE sets the count to 3, which is 18 bytes
     * ending at +$37, this record's last. A fourth would not fit, and
     * that exact fit is a second witness that mode 3's record is this
     * one: the type $07 group is $28 bytes and could not hold three. */
    struct sis_sight_tri sight[3]; /* +$26..$37 */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, vel_y) == 0x04);
SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, anim) == 0x1C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, unk_25) == 0x25);
SIS_LAYOUT_ASSERT(sizeof(struct sis_bird_rec) == 0x38);
SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, mode) == 0x1A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_bird_rec, sight) == 0x26);
SIS_MOB_HEAD_AGREES(sis_bird_rec);

/* Type $29: thirty-six records at $401650 on a $10 stride, and THE ONLY
 * KIND WITH NO POSITION TRIPLE. $1B272 reaches them directly rather
 * than through a pointer table, and the box comes from a tile pair in
 * BYTES scaled by eight rather than from a fixed-point position: the
 * map's note records that this array was once spelled as an offset into
 * a cell block, which is why the base is its own cell now.
 *
 * ATARI'S WORD FOR THESE IS ALIEN, section 2.1.5 of the design document:
 * "parts of the playfield which detach themselves to attack" the player
 * or the steelie. WE SPELL IT ENEMY HERE, which is this project's choice
 * and not the ROM's, so cite the design document rather than this type
 * when the question is what Atari called something.
 *
 * TWO THINGS ARE CALLED ENEMY NOW. The word already runs through the
 * differentials and docs/record-format.md meaning the TYPE 4 actors, the
 * Marble Munchers at $401302, whose layout is sis_actor_rec. Those are a
 * different array, a different stride and a different kind; the type $29
 * records here are the detaching playfield. Neither reads the other, so
 * nothing can silently cross, but prose saying "the enemy record" is
 * ambiguous and should name the type.
 *
 * The behavior is measured, at frame 7232 of all_levels on level word 3.
 * $186AC builds all 36 as three patches of twelve, each three tiles wide
 * by four deep, at heights constant per patch, so they sit flush in the
 * floor rather than forming a ramp. +$02 is a COUNTDOWN staggered by 40
 * across a patch, not an index: $18498 decrements it every second frame,
 * and at zero $184A4 sets +$08 while $184AC writes $FFFF over the timer,
 * after which the record carries its own moving position in +$08..+$0F
 * until $1853C reloads the timer with 100.
 *
 * The reserved spans are that machinery, and nothing here reads them.
 * They were called rows until the design document was checked. */
struct sis_enemy_rec {
    /* +$00. The index within this array: $1873A writes the loop counter
     * here and $187E0 reads it back to name the record to the display
     * list, which is the family's `index` doing the family's job. */
    uint8_t index;           /* +$00 */
    uint8_t res_01;          /* +$01 */
    /* +$02. A COUNTDOWN IN FRAMES, and -1 while the record is detached.
     *
     * THIS FIELD'S NOTE CALLED IT A TILE CODE, and the note said the
     * reading stood only because nothing had contradicted it. Reading
     * the two routines that write it does: $1874E seeds it from 24
     * STAGGERED MULTIPLES OF TWENTY at $242C6, $18566 reloads it from
     * 24 copies of ONE HUNDRED at $242F6, and $1844A decrements it
     * every frame and acts when it reaches zero or less. A tile code
     * that is counted down from a hundred is not a tile code.
     *
     * -1 IS STILL A MARKER and both readings agreed about that. $187DA
     * compares against it to find the detached records, and $1844A
     * writes it the moment a countdown expires. */
    int16_t delay SIS_BE;    /* +$02 */
    int8_t tile_x;           /* +$04 */
    int8_t tile_y;           /* +$05 */
    int16_t height;          /* +$06 */
    /* +$08, WHERE THE DETACH ANIMATION IS UP TO. $18492 advances it by
     * one long a frame while the delay is -1 and stops on a -1 in the
     * list itself, and $18478 points it at $21342 when a countdown
     * expires. So it is a cursor into a list of longs and not a pair of
     * words. */
    const struct sis_frame *const *seq SIS_BE;      /* +$08 */
    /* +$0C, THE PROJECTED SCREEN POSITION, written by $18972 in the
     * packing union sis_screenpos is: a column word and a row word in
     * one long. $1844A reads the ROW back at +$0E to decide which of
     * two sound tables a detaching record draws from, which is the only
     * reader of either half. */
    union sis_screenpos screen; /* +$0C */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_enemy_rec) == 0x10);
SIS_LAYOUT_ASSERT(offsetof(struct sis_enemy_rec, delay) == 0x02);
SIS_LAYOUT_ASSERT(offsetof(struct sis_enemy_rec, seq) == 0x08);
SIS_LAYOUT_ASSERT(offsetof(struct sis_enemy_rec, screen) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_enemy_rec, tile_x) == 0x04);
SIS_LAYOUT_ASSERT(offsetof(struct sis_enemy_rec, height) == 0x06);

/* Type $2A: the two HUD records at $40098C on a $0C stride. THREE PLAIN
 * WORDS AND NO FIXED POINT: $1B2C8 reads the first at the base with no
 * displacement, and all three are whole numbers rather than the high
 * halves of longs. */
struct sis_hud_rec {
    int16_t x;               /* +$00 */
    int16_t y;               /* +$02 */
    int16_t z;               /* +$04 */
    /* +$06, THE PROJECTED POSITION OF THE WORLD TRIPLE ABOVE, and the
     * same `(column << 16) | row` long every other record carries.
     * $26F3E is the only reader: $2790A bounds the ROW at +$08 against
     * -$40 and $100 before drawing anything, and the COLUMN at +$06 is
     * what the two emits are placed from. Reading these as the triple's
     * own continuation is what the $0C stride would suggest and it is
     * wrong - +$00 through +$04 are world, these are screen. */
    union sis_screenpos screen; /* +$06..$09 */
    /* +$0A. WHICH OF TWO SPRITE PAIRS TO DRAW, and it moves the column
     * as well as the code: clear takes codes $100/$101 at column +$0C,
     * set takes $102/$103 at column +$17. */
    uint8_t style;           /* +$0A */
    uint8_t res_0B;          /* +$0B */
} SIS_BE_STRUCT;

/* Type $2C: THE DRIFTING MARBLES, TEN BYTES EACH, AND THEY OVERLAY THE
 * DRIVE RECORDS. $27906 reads them at SIS_DRIVEREC_ADDR with `mulu.w
 * #$a` where sis_drivetab's own records sit on a $56 stride from the
 * same base, so the two layouts share the memory and never the frame:
 * these are what the attract screens and the congratulations screen
 * draw, and sis_attract_count is how many of them are live (three in
 * attract state 2, six on high-score entry, 28 on the congratulations
 * screen). $18DCA is the other routine that walks them on this stride.
 *
 * NO CELL OF ITS OWN, deliberately. The map's overlap check is flat and
 * a second row at $400A9C would have to be a lie about one of the two
 * readings; the honest form is one cell under the name its larger
 * reading earned and this overlay beside it. SIS_DRIVEREC_ADDR is the
 * base for both.
 *
 * TWELVE-POINT-FOUR, NOT WHOLE NUMBERS: $2791C and $27922 are both
 * `asr.w #4` on the way out, which is a fixed-point position with four
 * fractional bits and not the sixteen every `union sis_fixed` field in
 * this tree carries. Shifting by four is the whole conversion. */
struct sis_drift_rec {
    int16_t col SIS_BE;      /* +$00  12.4, >> 4 for the column */
    int16_t row SIS_BE;      /* +$02  12.4, >> 4 then + $10 */
    uint8_t res_04[4];       /* +$04..$07 */
    /* +$08. THE CODE BOTH EMITS ARE BUILT FROM, or'd with $10001 for the
     * first and $10003 for the second: the high half of that constant
     * lands in the y stream's low bits and the low half picks the pair,
     * so one record draws two objects two codes apart. */
    int16_t code SIS_BE;     /* +$08 */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_drift_rec) == 10);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drift_rec, row) == 0x02);
SIS_LAYOUT_ASSERT(offsetof(struct sis_drift_rec, code) == 0x08);

SIS_LAYOUT_ASSERT(sizeof(struct sis_hud_rec) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_hud_rec, z) == 0x04);
SIS_LAYOUT_ASSERT(offsetof(struct sis_hud_rec, screen) == 0x06);
SIS_LAYOUT_ASSERT(offsetof(struct sis_hud_rec, style) == 0x0A);

#endif /* SISYPHUS_MOBREC_H */
