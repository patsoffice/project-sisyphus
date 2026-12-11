/* Sisyphus round preparation.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The first half of $10504, from $1050C to $1079C: clear the round
 * state, run the setup leaves in the ROM's order, stage the level
 * banner blits, upload each player's slot word, copy the level
 * table, and scroll the playfield in.
 *
 * $10504 holds three values in registers for its whole length, and
 * they are the first three fields here: the menu/level word at
 * $400394, the player-count word at $400396, and the master-state
 * word at $400390. Every other address is a field too, so a host
 * fixture can place the whole round in its own image - the same
 * property every other routine in this port has.
 *
 * The callee contexts are POINTERS rather than embedded structs.
 * The ROM's leaves all read the same globals, so a caller builds
 * each context once and shares it; embedding would force a caller
 * to keep twenty copies in step.
 */
#ifndef SISYPHUS_ROUND_H
#define SISYPHUS_ROUND_H

#include <stdint.h>

#include "bios.h"
#include "dchain.h"
#include "display.h"
#include "slots.h"
#include "tile.h"

/* The cells $1050C to $1079C reads or writes. Names follow the
 * cartridge addresses, which the comments give in full. */
struct sis_round_cells {
    uint32_t w394;   /* $400394, the menu/level word (A2) */
    uint32_t w396;   /* $400396, the player-count word (D2) */
    uint32_t w390;   /* $400390, the master-state word */
    uint32_t f39a;   /* $40039A, the frame-request byte */
    uint32_t f39c;   /* $40039C, the count-derived byte */
    uint32_t w000;   /* $400000, the scroll word */
    uint32_t w002;   /* $400002, its shadow */
    uint32_t f006;   /* $400006 */
    uint32_t f008;   /* $400008 */
    uint32_t f00a;   /* $40000A */
    uint32_t f75c;   /* $40075C */
    uint32_t f75e;   /* $40075E, set to 1 */
    uint32_t f760;   /* $400760 */
    uint32_t f762;   /* $400762 */
    uint32_t f76a;   /* $40076A */
    uint32_t w768;   /* $400768, set to -1 */
    uint32_t l970;   /* $400970 */
    uint32_t l974;   /* $400974 */
    uint32_t l978;   /* $400978 */
    uint32_t l408;   /* $400408, set to the l40c address */
    uint32_t l40c;   /* $40040C, the value stored into l408 */
    uint32_t w45c;   /* $40045C */
    uint32_t f45e;   /* $40045E */
    uint32_t f460;   /* $400460, set to $FF */
    uint32_t l97c;   /* $40097C, the long $144E4 is framed around */
    uint32_t slots;  /* $400018, the first player slot */
    uint32_t snd7a;  /* $1EF7A, holding the level-0 jingle id */
};

/* The four banner descriptors and their attributes, in the order
 * $10696, $106A2, $106BC and $106C8 ask for them. The last two go
 * only in a two-player round. On the cartridge they are $22B16,
 * $22B22, $22B2E and $22B3A. */
struct sis_round_banners {
    uint32_t desc[4];
    uint16_t attr[4];
};

/* Everything the leaves need, gathered once. */
struct sis_round_prep {
    uint8_t *mem;
    struct sis_round_cells at;
    struct sis_round_banners banner;
    /* $10504's own frame pacing, through $28DEA. */
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    /* The staged $2572 requests; the board's BIOS does the work. */
    struct bios_blit *blit;
    /* The leaves, in call order. */
    struct sis_palclear *pal;          /* $121A6 */
    const struct sis_peninit *pen;     /* $283C2 */
    const struct sis_armreset *arm;    /* $10392 */
    struct sis_wordcopy *wcopy;        /* $11AC2 */
    const struct sis_144e4 *trans;     /* $144E4 */
    struct sis_12fd0 *helper;          /* $12FD0 */
    uint16_t *play;                    /* the playfield $1344C paints */
    const struct sis_tilemem *tiles;   /* $1344C and $16F6C */
    uint32_t lvl6;                     /* $1344C's level base */
    const struct sis_upreq *upreq;     /* $1344C */
    const struct sis_paintreq *paint;  /* $16F6C */
    int *d6;                           /* the painter's carry-out */
    struct sis_setup *setup;           /* $259B4 */
    const struct sis_btables *build;   /* $26F3E */
    const struct sis_ext_tables *ext;  /* $26F3E's extents tables */
    struct sis_bpage *pages;           /* $26F3E's two pages */
    uint8_t *list;                     /* $26F3E's queue */
    uint16_t *count;                   /* $26F3E's entry count */
    unsigned opt_ae;                   /* $26F3E's option word */
    struct sis_curseed *cur;           /* $26E14 */
    const struct sis_scoreup *score;   /* $28624 */
    const struct sis_slotword *sword;  /* $286EE */
    struct sis_lvltable *lvl;          /* $26B2A */
    uint32_t snd_dis;                  /* $158AC's disable byte */
    uint32_t snd_latch;                /* $158AC's latch */
};

/* $1050C to $1079C. Returns nothing: $10504's own D0 at this point
 * is whatever its last leaf left, and nothing reads it until the
 * rts at $10FCC. */
void sis_round_prep(const struct sis_round_prep *t);

#endif /* SISYPHUS_ROUND_H */
