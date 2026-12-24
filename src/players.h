/* The player slot record: two on a $E2 stride at $400018.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A STRUCT BECAUSE ATARI'S SOURCE READ ONE, and the instruction stream
 * is what says so. $259B4 opens with
 *
 *   $259B8  movea.l #0x400018,A2
 *
 * and then reaches every field through that register: `(0x18,A2)` for
 * the status, `(0xc,A2)` and `(0x10,A2)` for the position, `(0x70,A2)`
 * and `(0x71,A2)` for the cursor, advancing A2 by $E2 per slot. A
 * pointer walked with member offsets is a struct in the source it was
 * compiled from. $1BAB2 and $1BB08 are handed the same pointer on the
 * stack and read at the same offsets.
 *
 * Contrast the cells: $400690, $4006A2 and the rest are read as
 * `move.w (0x00400690).l`, an absolute address with no base register,
 * which is a GLOBAL VARIABLE and is declared as one in build/recmap.h.
 * Nothing here should hold a field the ROM reaches that way.
 *
 * ONLY FIELDS WITH A READER. This struct named sixty-six, sixteen of
 * them `unk_`, carried over from src/records.h with the ports that
 * read them; forty-three had no live reader at all. A field name with
 * no reader is not free: it reads as a finished map, and two of the
 * bugs this project has had were an offset named as the wrong thing.
 * The gaps below are spelled as reserved bytes rather than guessed at,
 * and a field earns a name when a routine that reads it lands.
 *
 * THE GAPS ARE CHECKED. sizeof against the $E2 stride is asserted in
 * build/recmap.h, so a reserved run of the wrong length fails the
 * build rather than silently shifting every field after it.
 */
#ifndef SISYPHUS_PLAYERS_H
#define SISYPHUS_PLAYERS_H

#include <stddef.h>
#include <stdint.h>

#include "memmap.h"
#include "romabi.h"

struct sis_player_rec {
    union sis_fixed vel_x;   /* +$00  folded into pos_x */
    union sis_fixed vel_y;   /* +$04 */
    union sis_fixed unk_08;  /* +$08  cleared with the velocities */
    union sis_fixed pos_x;   /* +$0C  $259A2 writes, $1BB08 reads */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14  $1CC62's answer, hop arc in the high word */
    uint8_t status;          /* +$18  ZERO IS DEAD; every tick tests it */
    /* +$19 is the index within this record's own array: $10392 stores
     * its loop counter here. Not a global object id. */
    uint8_t index;           /* +$19 */
    uint8_t mode;            /* +$1A  drives the dispatch */
    /* +$1B is copied from spawn element byte 6, so it is a per-spawn
     * attribute out of level data rather than a type the code assigns. */
    uint8_t spawn_attr;      /* +$1B */
    /* THE SHADOW FLAG. $12820 clears it before the window is even
     * read and $1283A sets it to 1 for a slot inside, so a slot that
     * fails the window comes back clear whatever it held before. */
    uint8_t shadow;          /* +$1C */
    uint8_t res_1D[3];       /* +$1D..$1F */
    /* SCREEN Y, and signed. $12824 reads it as a word and $12830 and
     * $12834 bracket it against -$10 and $100 with signed branches,
     * which is the 240-row display with room to sit above the top.
     * $1BAA8 is what writes it: $B5 then $B4 across frames 387 and
     * 389, a tracked position rather than a flag. */
    int16_t screen_y;        /* +$20 */
    /* TWO LONGS, not twelve loose bytes: $25AA4 and $25AA8 clear
     * exactly these two as aligned longs and leave +$2A..$2D alone. */
    uint32_t unk_22 SIS_BE;  /* +$22 */
    uint32_t unk_26 SIS_BE;  /* +$26 */
    uint8_t res_2A[12];      /* +$2A..$35 */
    uint8_t support_state;   /* +$36 */
    uint8_t res_37[31];      /* +$37..$55 */
    uint8_t drag;            /* +$56 */
    uint8_t countdown;       /* +$57 */
    uint8_t cls;             /* +$58 */
    uint8_t unk_59;          /* +$59  cleared with cls above level 2 */
    uint32_t script_5A SIS_BE; /* +$5A */
    uint8_t res_5E[9];       /* +$5E..$66 */
    uint8_t effect_on;       /* +$67 */
    uint8_t res_68[2];       /* +$68..$69 */
    uint16_t bonus_units SIS_BE; /* +$6A  survives above level 2 */
    uint8_t unk_6C;          /* +$6C  $25AF4 stores 9 */
    uint8_t res_6D[1];       /* +$6D */
    /* THREE BYTES, NOT AN ARRAY OF FOUR. This was `def_cur[4]`, and
     * the array is the one shape in this struct the ROM does not
     * justify: $259DA, $259DE and $25AFA are three separate `move.b`
     * stores of $FF, at +$71, +$70 and +$6E, and nothing touches +$6F
     * or indexes the run. Three stores grouped into an array is a
     * guess about what they have in common. */
    uint8_t unk_6E;          /* +$6E  $25AFA stores $FF */
    uint8_t res_6F[1];       /* +$6F  never touched */
    uint8_t unk_70;          /* +$70  $259DE stores $FF */
    uint8_t unk_71;          /* +$71  $259DA stores $FF */
    uint8_t res_72[2];       /* +$72..$73 */
    /* THE WIND ROSE, AND THE ROM SHOWS BOTH SUBSCRIPTS. $1C408 is one
     * instruction, and its read addresses are slot+$74, +$84 and +$94:
     * its base advances by $10 under the literal `MOVEQ #$3` trip count
     * at $1C442, which is the first subscript. $1C4A4, $1C4B0 and
     * $1C4BC each walk the eight words inside one group, which is the
     * second. $25B40 seeds all three from $1D3F4 and $1D3FC.
     *
     * SIGNED, because the seeds are: the tables hold $FE and $FC, and
     * the six entries $1C402 derives per group are negations and sums
     * of the first two. */
    int16_t rose[3][8];      /* +$74..$A3 */
    uint8_t res_A4[32];      /* +$A4..$C3 */
    uint16_t score_acc SIS_BE; /* +$C4 */
    uint8_t res_C6[4];       /* +$C6..$C9 */
    /* $1C448 increments this and $1C454 wraps it at 8, one per rose
     * entry; $25B40 clears it. */
    uint8_t rose_phase;      /* +$CA */
    uint8_t unk_CB;          /* +$CB  cleared with the flags */
    uint8_t res_CC[5];       /* +$CC..$D0 */
    uint8_t unk_D1;          /* +$D1  cleared with the flags */
    uint8_t res_D2[6];       /* +$D2..$D7 */
    uint8_t flag_d8;         /* +$D8 */
    uint8_t res_D9[9];       /* +$D9..$E1 */
} SIS_BE_STRUCT;

/* THE OFFSETS, which are what the reserved runs above are for: each
 * assert fails if any gap before it is the wrong length. The stride
 * assert in build/recmap.h closes the last one. */
SIS_CT_ASSERT(offsetof(struct sis_player_rec, pos_x) == 0x0C);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, pos_y) == 0x10);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, ground) == 0x14);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, status) == 0x18);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, index) == 0x19);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, spawn_attr) == 0x1B);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_22) == 0x22);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_26) == 0x26);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, support_state) == 0x36);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, drag) == 0x56);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, countdown) == 0x57);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, cls) == 0x58);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, script_5A) == 0x5A);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, effect_on) == 0x67);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, bonus_units) == 0x6A);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_6C) == 0x6C);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_6E) == 0x6E);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_70) == 0x70);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_71) == 0x71);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_CB) == 0xCB);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, unk_D1) == 0xD1);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, score_acc) == 0xC4);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, shadow) == 0x1C);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, screen_y) == 0x20);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, rose) == 0x74);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, rose_phase) == 0xCA);
/* Both subscripts, so a group that lost an entry fails here rather
 * than silently shifting $1C402's stride. */
SIS_CT_ASSERT(sizeof(((struct sis_player_rec *)0)->rose) == 48);
SIS_CT_ASSERT(sizeof(((struct sis_player_rec *)0)->rose[0]) == 16);
SIS_CT_ASSERT(offsetof(struct sis_player_rec, flag_d8) == 0xD8);
SIS_CT_ASSERT(sizeof(struct sis_player_rec) == 0xE2);

#endif /* SISYPHUS_PLAYERS_H */
