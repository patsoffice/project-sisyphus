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
#include "setup.h"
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
    /* No `mem`: every address below is absolute. */
    struct sis_round_cells at;
    struct sis_round_banners banner;
    /* $10504's own frame pacing, through $28DEA. */
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    /* The staged $2572 requests; the board's BIOS does the work. */
    struct bios_blit *blit;
    /* The leaves, in call order. */
    /* No `pal`: sis_palclear takes nothing, like $121A6. */
    /* No `arm`: sis_armreset takes nothing. */
    struct sis_wordcopy *wcopy;        /* $11AC2 */
    const struct sis_144e4 *trans;     /* $144E4 */
    const struct sis_12fd0 *helper;    /* $12FD0 */
    uint16_t *play;                    /* the playfield $1344C paints */
    const struct sis_tilemem *tiles;   /* $1344C and $16F6C */
    /* No `lvl6` and no `paint`: $1344C reads sis_level_dir's last
     * entry as an instruction literal, and $16F6C's four fields were
     * two map cells and two immediates. */
    const struct sis_upreq *upreq;     /* $1344C */
    int *d6;                           /* the painter's carry-out */
    /* NO `setup`. $259B4 takes no arguments, so there is nothing for a
     * caller to hand it: see src/setup.h. */
    /* No `build`: sis_build takes no table context - all thirteen
     * of its addresses are $26F3E's own operands. */
    const struct sis_ext_tables *ext;  /* $26F3E's extents tables */
    struct sis_bpage *pages;           /* $26F3E's two pages */
    uint8_t *list;                     /* $26F3E's queue */
    uint16_t *count;                   /* $26F3E's entry count */
    unsigned opt_ae;                   /* $26F3E's option word */
    struct sis_curseed *cur;           /* $26E14 */
    struct bios_blit *score;           /* $28624's witness */
    const struct sis_slotword *sword;  /* $286EE */
    struct sis_lvltable *lvl;          /* $26B2A */
    uint32_t snd_dis;                  /* $158AC's disable byte */
    uint32_t snd_latch;                /* $158AC's latch */
};

/* $1050C to $1079C. Returns nothing: $10504's own D0 at this point
 * is whatever its last leaf left, and nothing reads it until the
 * rts at $10FCC. */
void sis_round_prep(const struct sis_round_prep *t);

/* $1079C to $10928, the one-player-per-side continue countdown.
 *
 * Runs only for a two-player round whose $4003E0 byte is 2 and
 * whose $4003A4 index is not $FF. $4003A4 also picks the side:
 * zero takes the first string and pen, non-zero the second.
 *
 * The countdown renders 5 and waits a second, then renders 4, 3,
 * 2, 1 and 0 with a third of a second between them, bumping the
 * player's +$6A word by one each time and re-uploading it. Then
 * it waits half a second, erases the string, and re-inits the pen
 * table.
 *
 * On the cartridge the strings are $22B06 and $22B1E, the pens
 * $2800 and $2C00, the column table $1D362 and the arm table
 * $1EFF6. */
struct sis_round_cont {
    /* No `mem`: every address below is absolute. */
    uint32_t w396;    /* $400396, the player-count word */
    uint32_t w390;    /* $400390, the master word sis_delay watches */
    uint32_t e0;      /* $4003E0, which must hold 2 */
    uint32_t a4;      /* $4003A4, the side index */
    uint32_t strings[2];
    uint16_t pens[2];
    uint32_t xtab;    /* $1D362, a column byte per side */
    /* No `armtab`: it held $1EFF6, which every one of that
     * table's thirteen references reaches as an instruction
     * operand - sis_extab_t1 in the map. */
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    struct bios_blit *blit;
    const struct sis_textblit *text;
    const struct sis_slotword *sword;
    const struct bios_dereg *dereg;
};

/* Answers 1 when the countdown ran and 0 when the gate was shut,
 * which is what $107B0, $107BC and $107C8 decide. */
int sis_round_continue(const struct sis_round_cont *t);

/* $10F00 to $10FCC, the tail every path through $10504 reaches.
 *
 * Bumps the frame counter, plays the level's own jingle, then
 * walks the player slots: each LIVE slot gets its +$6E set to 5,
 * its +$1A cleared and its two leading longs zeroed, and each
 * live one also counts into $4003E0 - but the slot-word upload
 * happens for EVERY slot, live or not, because $10F38 jumps past
 * only the clears.
 *
 * Then level 3 gets jingle $43, level 5 clears $400460, the
 * continue index is parked at $FF, $40076C is raised, and
 * $400444 takes a fresh random byte.
 *
 * On the cartridge the jingle table is $1EF3A, indexed by the
 * menu word. */
struct sis_round_tail {
    /* No `mem`: every address below is absolute. */
    uint32_t w394;    /* $400394, the menu/level word */
    uint32_t w396;    /* $400396, the player-count word */
    uint32_t f3f0;    /* $4003F0, the frame counter */
    uint32_t e0;      /* $4003E0, recounted here */
    uint32_t a4;      /* $4003A4, parked at $FF */
    uint32_t f460;    /* $400460, cleared on level 5 */
    uint32_t f76c;    /* $40076C, raised */
    uint32_t f444;    /* $400444, the random byte */
    uint32_t sndtab;  /* $1EF3A, a jingle id per level */
    uint32_t slots;   /* $400018, the first player slot */
    uint16_t *state;  /* $13A98's generator state */
    const struct sis_slotword *sword;
    uint32_t snd_dis;
    uint32_t snd_latch;
};

void sis_round_tail(const struct sis_round_tail *t);

/* $10928 to $10AC0, the level banner and the bonus hand-out.
 *
 * Blits three strings - one of two banners picked by whether the
 * menu word has reached 2, then one string per level from each of
 * two tables - and then counts a bonus down to zero, five at a
 * time, awarding five to every live arm record on each tick.
 *
 * The bonus itself comes through two tables: the difficulty bits
 * at $4003DC pick a byte from the first, that byte picks a long
 * from the second, and the menu word indexes the result. It is a
 * SIGNED byte, so a value that is not a multiple of five ends the
 * count below zero rather than on it.
 *
 * The tail waits 60 frames less the bonus it started with, so the
 * whole phase takes about the same time whatever the bonus was.
 *
 * On the cartridge the banners are $2291E and $22942, the string
 * tables $1F11E and $1F136, the bonus tables $1F16C and $1F174,
 * and the arm table $1EFF6. */
struct sis_round_text {
    /* No `mem`: every address below is absolute. */
    uint32_t w394;    /* $400394, the menu/level word */
    uint32_t w396;    /* $400396, the player-count word */
    uint32_t w390;    /* $400390, the master word sis_delay watches */
    uint32_t dc;      /* $4003DC, whose low three bits pick the bonus */
    uint32_t banners[2];
    uint16_t battr;   /* the banner attribute, $3000 */
    uint32_t tab11e;  /* a string per level, blitted at $3000 */
    uint32_t tab136;  /* a string per level, blitted at $3400 */
    uint32_t tab16c;  /* a byte per difficulty */
    uint32_t tab174;  /* a long per that byte */
    /* No `armtab`: it held $1EFF6, which every one of that
     * table's thirteen references reaches as an instruction
     * operand - sis_extab_t1 in the map. */
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    struct bios_blit *blit;
    const struct sis_textblit *text;
    const struct sis_slotword *sword;
    const struct bios_dereg *dereg;
};

void sis_round_text(const struct sis_round_text *t);

/* $10AC0 to $10F00, the two-player continue offer. Lives in
 * round2.c rather than round.c, for image space only.
 *
 * Runs only when there are two players, $400398 is set, the menu
 * word is past 1, and one of the two slots is DEAD - that dead
 * slot is the one being offered a continue, and the score shown
 * is the other player's, clamped to 99.
 *
 * The dead slot's own +$19 index picks everything else: which of
 * two string sets is staged, and the column the whole prompt is
 * laid out in ($12 for one side, 6 for the other).
 *
 * Then it waits. Each frame it recomputes whether the asking
 * price is affordable, picks one of three prompt strings from
 * that, and blinks the prompt on a 40-frame cadence. It charges
 * when $4003AC's bit 1 is set or when the coin word at $4003EA
 * changes, and it leaves when $40039E reaches -1, when $4003AC's
 * bit 0 is set, or when a charge succeeds.
 *
 * A charge that succeeds books the time, writes the score into
 * the dead slot, sets BOTH slots live, and re-runs $259B4.
 *
 * On the cartridge the banner is $22DF2, the row strings $22EB2
 * through $22EC2, and the two string sets live at $22E56 to
 * $22EC2. */
struct sis_cont_strings {
    uint32_t prompt;   /* the line the blink shows and hides */
    uint32_t afford;   /* shown while the price is met */
    uint32_t last;     /* shown when the margin is exactly -1 */
    uint32_t over;     /* shown otherwise */
    uint32_t blank;    /* the line that hides the prompt */
};

struct sis_round_offer {
    /* No `mem`: every address below is absolute. */
    uint32_t w394;    /* $400394, the menu/level word */
    uint32_t w396;    /* $400396, the player-count word */
    uint32_t w390;    /* $400390, the master word */
    uint32_t f398;    /* $400398, the offer request */
    uint32_t w39e;    /* $40039E, whose -1 ends the wait */
    uint32_t f3a0;    /* $4003A0, set to 9 */
    uint32_t f3a2;    /* $4003A2, set to 5 */
    uint32_t f3ac;    /* $4003AC, the two request bits */
    uint32_t w3ea;    /* $4003EA, the coin word */
    uint32_t dc;      /* $4003DC, whose $3000 bits halve the price */
    uint32_t slots;   /* $400018, the first player slot */
    /* No `armtab`: it held $1EFF6, which every one of that
     * table's thirteen references reaches as an instruction
     * operand - sis_extab_t1 in the map. */
    uint32_t banner;  /* $22DF2 */
    uint32_t rows[9]; /* the nine staged row strings */
    int8_t cols[2];   /* the layout column per side */
    struct sis_cont_strings sets[2];
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    struct bios_blit *blit;
    const struct sis_textblit *text;
    const struct bios_dereg *dereg;
    const struct bios_state *bios;
    /* NO `setup`, for the reason above: $259B4's arity is zero. */
    uint32_t snd_dis;
    uint32_t snd_latch;
};

/* Answers 1 when a continue was bought, 0 when the offer was not
 * made or was declined. */
int sis_round_offer(const struct sis_round_offer *t);

/* $10504 whole: the round-setup driver the setup machine calls.
 *
 * $1050C always runs the prep. Then $107A4 forks on the master
 * state: a 1 goes straight to the continue offer, entering it at
 * $10AC0 where $400082 is stamped, and skips both the countdown
 * and the level text. Anything else runs the countdown - which
 * decides for itself whether it applies - then the level text,
 * and falls into the offer at $10AC8, past that store. Every
 * path ends in the tail. */
struct sis_10504 {
    /* No `mem`: every address below is absolute. */
    uint32_t w390;   /* $400390, the state $107A4 forks on */
    uint32_t w082;   /* $400082, stamped only on the 1 path */
    const struct sis_round_prep *prep;
    const struct sis_round_cont *cont;
    const struct sis_round_text *text;
    const struct sis_round_offer *offer;
    const struct sis_round_tail *tail;
};

void sis_10504(const struct sis_10504 *t);

#endif /* SISYPHUS_ROUND_H */
