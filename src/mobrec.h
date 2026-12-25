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
 * ONLY THE FOUR ARE DECLARED. Bytes 0 to 3 are read by nothing $1B12A
 * reaches, so they are reserved rather than guessed at. */
struct sis_frame {
    uint8_t res_00[4];       /* +$00..$03  not reached from here */
    int8_t off_x;            /* +$04 */
    int8_t off_y;            /* +$05 */
    int8_t ext_x;            /* +$06 */
    int8_t ext_y;            /* +$07 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(offsetof(struct sis_frame, off_x) == 0x04);
SIS_CT_ASSERT(offsetof(struct sis_frame, ext_y) == 0x07);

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

/* Type $02: the two marbles, $4009A4 on a $7C stride. $1B12A reads
 * nothing but the position triple, which is why this type has no fields
 * past it. */
struct sis_marble_rec {
    uint8_t res_00[0x0C];    /* +$00..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    /* THE LIVENESS BYTE, read by $17CB8's second sweep at $17D5E. It
     * tests `tst.b` and skips the record on zero, exactly as it does for
     * a player at the same offset, which is what makes this the same
     * field and not a coincidence of layout. */
    uint8_t status;          /* +$18 */
    uint8_t res_19[0x63];    /* +$19..$7B */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_marble_rec) == 0x7C);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, status) == 0x18);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_marble_rec, ground) == 0x14);

/* Types $03, $05, $06, $0A, $0B, $0C and $0D: the drive records,
 * $400A9C on a $56 stride, twenty-five of them. SEVEN KINDS SHARE ONE
 * ARRAY, which is why the kind byte and not the array decides the box:
 * $1B12A's switch picks the z offset and height per kind and reads the
 * same frame cursor at +$3E for all of them. */
struct sis_drive_rec {
    uint8_t res_00[0x0C];    /* +$00..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t res_18[0x26];    /* +$18..$3D */
    sis_ptr anim SIS_BE;     /* +$3E  struct sis_frame ** */
    uint8_t res_42[0x14];    /* +$42..$55 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_drive_rec) == 0x56);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_drive_rec, anim) == 0x3E);

/* Type $04: the four marble munchers, $401302 on a $60 stride. */
struct sis_actor_rec {
    uint8_t res_00[0x0C];    /* +$00..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t status;          /* +$18  $17D9E's third sweep skips on zero */
    uint8_t res_19[0x3F];    /* +$19..$57 */
    sis_ptr anim SIS_BE;     /* +$58  struct sis_frame ** */
    uint8_t res_5C[4];       /* +$5C..$5F */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_actor_rec) == 0x60);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, status) == 0x18);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_actor_rec, anim) == 0x58);

/* Type $0E: the seven acid pools, $401482 on a $42 stride. */
struct sis_acid_rec {
    uint8_t res_00[0x0C];    /* +$00..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t res_18[0x22];    /* +$18..$39 */
    sis_ptr anim SIS_BE;     /* +$3A  struct sis_frame ** */
    uint8_t res_3E[4];       /* +$3E..$41 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_acid_rec) == 0x42);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_acid_rec, anim) == 0x3A);

/* Types $07, $08 and $09: nine records at $401890 on a $28 stride.
 *
 * THE BYTE AT +$1A PICKS THE HEIGHT, and it is compared against 2 at
 * $1B33E: a 2 puts the box eight below the ground with no height, and
 * anything else puts it at the ground six tall. */
struct sis_t789_rec {
    uint8_t res_00[0x0C];    /* +$00..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t res_18[2];       /* +$18..$19 */
    uint8_t mode;            /* +$1A */
    uint8_t res_1B;          /* +$1B */
    sis_ptr anim SIS_BE;     /* +$1C  struct sis_frame ** */
    uint8_t res_20[8];       /* +$20..$27 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_t789_rec) == 0x28);
SIS_CT_ASSERT(offsetof(struct sis_t789_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_t789_rec, mode) == 0x1A);
SIS_CT_ASSERT(offsetof(struct sis_t789_rec, anim) == 0x1C);

/* Type $0F: ten records at $4019F8 on a $38 stride. Same +$1A test as
 * the type $07 group above, and NO FRAME: both arms use fixed numbers,
 * so this type reaches no sprite at all. */
struct sis_f0f_rec {
    uint8_t res_00[0x0C];    /* +$00..$0B */
    union sis_fixed pos_x;   /* +$0C */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14 */
    uint8_t res_18[2];       /* +$18..$19 */
    uint8_t mode;            /* +$1A */
    uint8_t res_1B[0x1D];    /* +$1B..$37 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_f0f_rec) == 0x38);
SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_f0f_rec, mode) == 0x1A);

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
    uint8_t res_00[4];       /* +$00..$03, +$02 is the detach countdown */
    int8_t tile_x;           /* +$04 */
    int8_t tile_y;           /* +$05 */
    int16_t height;          /* +$06 */
    uint8_t res_08[8];       /* +$08..$0F, the detached position */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_enemy_rec) == 0x10);
SIS_CT_ASSERT(offsetof(struct sis_enemy_rec, tile_x) == 0x04);
SIS_CT_ASSERT(offsetof(struct sis_enemy_rec, height) == 0x06);

/* Type $2A: the two HUD records at $40098C on a $0C stride. THREE PLAIN
 * WORDS AND NO FIXED POINT: $1B2C8 reads the first at the base with no
 * displacement, and all three are whole numbers rather than the high
 * halves of longs. */
struct sis_hud_rec {
    int16_t x;               /* +$00 */
    int16_t y;               /* +$02 */
    int16_t z;               /* +$04 */
    uint8_t res_06[6];       /* +$06..$0B */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_hud_rec) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_hud_rec, z) == 0x04);

#endif /* SISYPHUS_MOBREC_H */
