/* Sisyphus setup-machine leaves.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The small routines $11452 and $11428 sequence on their way into
 * a round: the playfield and text clears, the status-bar blit,
 * the descriptor strings, and the object-list reset.
 *
 * Every address is a field, as everywhere else in this port, so a
 * host fixture can place them in its own image.
 */
#ifndef SISYPHUS_MACHINE_H
#define SISYPHUS_MACHINE_H

#include <stdint.h>

#include "bios.h"
#include "display.h"
#include "extents.h"
#include "respawn.h"
#include "round.h"
#include "slots.h"
#include "terrain.h"

/* $12174: clear 2048 longs from `base` - the whole playfield,
 * which is $A00000 on the board. */
void sis_12174(uint8_t *mem, uint32_t base);

/* $12186: the strided clear the master machine's state 3 runs,
 * sixty-four rows of eighteen longs at a stride of 128.
 *
 * Both counts are dbf counters, so they run one more time than
 * they read: $1218C's #$3F is SIXTY-FOUR rows and $12190's #$11 is
 * EIGHTEEN longs. The inner counter is reloaded INSIDE the outer
 * loop - $121A0's dbf returns to $12190, not to $12194 - which is
 * what makes every row clear eighteen rather than only the first.
 *
 * THE GAP IS PART OF THE CONTRACT. Each row clears 72 bytes and
 * $1219A then skips $38, which is 56, so 56 of every 128 bytes are
 * left alone and the whole span is 8192 bytes. Clearing it
 * contiguously would look right to any check that only inspected
 * what was cleared; diff_12186.rhai checks the fourteen untouched
 * longs after each row instead.
 *
 * On the board the base is $A00006, so this is video RAM rather
 * than work RAM - a field, as it is for sis_12174. */
void sis_12186(uint8_t *mem, uint32_t base);

/* $17044: copy six rows of twenty words from `src` into `dst`,
 * the destination advancing 64 words a row where the source runs
 * straight through. $1705E adds $58 after the twenty words have
 * already moved a0 by $28, which is what makes the row stride
 * $80. On the board the source is $19F04 and the destination
 * $A00116, so this is the status bar. */
void sis_17044(uint8_t *mem, uint32_t src, uint32_t dst);

/* $28C7E: blank the text layer from a row onwards, one cell at a
 * time through bios_tpoke. The row arrives as the low word of a
 * long and $28C84 shifts it left six, so the first cell cleared
 * is row*64 and the last is 1919 - $28C9C compares for
 * INEQUALITY, so a row past 29 would run the counter all the way
 * round rather than stopping. */
void sis_28c7e(uint8_t *mem, uint32_t base, int16_t row);

/* $28580: bring the text layer up through $31D0, then point four
 * descriptors at their string buffers. The ROM spells each as the
 * descriptor's +2 cell, so these are the cells $400412, $40041E,
 * $40042A and $400436 taking $4006AC, $4006D0, $4006E2 and
 * $4006F4. */
struct sis_28580 {
    struct bios_vinit v;
    uint32_t cells[4];
    uint32_t strings[4];
};

void sis_28580(uint8_t *mem, const struct sis_28580 *t);

/* $28CA6: reset the object list. Clears each of the 31 entry
 * records' type byte, runs $1B12A over it, and writes a
 * terminator into the matching queue byte; then builds the
 * display list TWICE, bumping the frame counter before each, and
 * waits a frame.
 *
 * The records are 14 bytes apart - $28CBC adds 14, not the $0E
 * stride the display builder's own walk uses, which is the same
 * number spelled differently. */
struct sis_28ca6 {
    uint8_t *mem;
    uint32_t recs;    /* $4001DC, 31 records at stride 14 */
    uint32_t queue;   /* $4003BC, one terminator byte each */
    uint32_t f3f0;    /* $4003F0, bumped before each build */
    uint32_t f39a;    /* $40039A, raised before the wait */
    const struct sis_ext_tables *ext;
    const struct sis_btables *build;
    struct sis_bpage *pages;
    uint8_t *list;
    uint16_t *count;
    unsigned opt_ae;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_28ca6(const struct sis_28ca6 *t);

/* $11428: the clear-down sequence. Waits a frame, clears the
 * palette and the playfield, brings the text layer up with its
 * descriptors, blanks the text from row 0, and resets the object
 * list. */
struct sis_11428 {
    uint8_t *mem;
    struct sis_palclear *pal;
    uint32_t play;                 /* $12174's base */
    const struct sis_28580 *desc;
    uint32_t text;                 /* $28C7E's base */
    const struct sis_28ca6 *olist;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_11428(const struct sis_11428 *t);

/* $18FD0: expand the run-length stream the level header's +$0C
 * long points at, into `dst`.
 *
 * Pairs of words, a count then a value, until a count of zero.
 * $18FE4 tests the count BEFORE reading the value, so the
 * terminator costs one word and not two; and $18FF2 compares
 * SIGNED, so a negative count writes nothing while still
 * consuming its value word.
 *
 * On the board the header cell is $400474 and the destination
 * $400478. */
void sis_18fd0(uint8_t *mem, uint32_t hdrcell, uint32_t dst);

/* $11FF8: draw the ten-row high-score table.
 *
 * `rank` is where the player's own new entry belongs, and rows
 * past it shift down by one to leave its gap - except when it is
 * $FF, which means there is none.
 *
 * The header line depends on a comparison the ROM only half
 * makes. $12006 sets the match flag once, before the loop, and
 * the loop only ever CLEARS it, so a mismatch on the first entry
 * can never be undone by a later match: the flag ends up
 * reporting whether BIOS entry 0 equals local record 0, and the
 * remaining nine iterations cannot change it. Modelled as the ROM
 * has it, loop and all.
 *
 * On the board the local records are at $1EEA0, eight bytes
 * apart, the master word at $400390, the matched header $228FA,
 * the unmatched one $22EA2, and the row buffer the long at
 * $40041E. */
struct sis_11ff8 {
    uint8_t *mem;
    uint32_t w390;     /* $400390, the master word */
    uint32_t recs;     /* $1EEA0, ten records eight bytes apart */
    uint32_t hdr_ok;   /* $228FA, blitted when the flag survives */
    uint32_t hdr_no;   /* $22EA2, staged when it does not */
    uint32_t rowbuf;   /* $40041E, the long holding the row buffer */
    uint32_t bios_ctl; /* $401FFC, for bios_hiscore */
    uint32_t bios_rec; /* $401F7A, its scratch record */
    struct bios_blit *blit;
    const struct sis_textblit *text;
};

void sis_11ff8(const struct sis_11ff8 *t, uint8_t rank);

/* $11654: the loader tail both state machines end in.
 *
 * Two block copies, then one of two three-copy flavours chosen by
 * the word at $4003EA, then a byte at $4003EE naming the flavour
 * that ran. Every destination is computed, so the arguments are the
 * whole of the behaviour.
 *
 * THE SHIFT SKIPS THE FIRST COPY rather than moving it. State 2
 * makes it $2000 and $011680 branches past the first descriptor's
 * call entirely; every later destination then drops by that much.
 *
 * THE FLAVOUR TESTS ARE SIGNED WORD COMPARES and -1 is singled out
 * before the range test, so:
 *
 *   -1, or $18 and above   flavour A, and $4003EE becomes 2
 *   $0C through $17        flavour B, and $4003EE becomes 1
 *   $00 through $0B, and
 *   every other negative   neither, and $4003EE is left alone
 *
 * $0116BE catches -1 exactly; $0116C6's BGT then sends anything
 * under $18 - every remaining negative included - to the flavour-B
 * range test, where $011738's BGT against $0C drops it.
 *
 * $01173E re-tests $18 inside flavour B and that test CANNOT fire,
 * because the flavour is only reached when $18 is already greater.
 * It is not reproduced here.
 *
 * State 3 returns after the two copies, before any of that.
 *
 * Both flavours use the same three destinations, $3800, $3000 and
 * $3C00, and differ only in their descriptors. Ten frames are
 * paced between the copies and none after the third.
 *
 * On the board the state word is $400392, the flavour word
 * $4003EA, the flavour byte $4003EE, the master word sis_delay
 * watches $400390, the two leading descriptors $22A26 and $22A32,
 * flavour A's three $22A7A, $22A86 and $22A92, and flavour B's
 * $22A56, $22A62 and $22A6E. */
struct sis_11654 {
    uint8_t *mem;
    uint32_t state;  /* $400392, the setup state word */
    uint32_t ea;     /* $4003EA, the word picking the flavour */
    uint32_t ee;     /* $4003EE, the byte naming the one that ran */
    uint32_t w390;   /* $400390, the master word sis_delay watches */
    uint32_t lead0;  /* $22A26, skipped when the shift is set */
    uint32_t lead1;  /* $22A32 */
    uint32_t fa[3];  /* $22A7A, $22A86, $22A92 */
    uint32_t fb[3];  /* $22A56, $22A62, $22A6E */
    struct bios_blit *blit;
    const struct bios_reg *reg;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_11654(const struct sis_11654 *t);

/* $11452: the setup state machine at $400392.
 *
 * A prologue, a four-way dispatch, and a tail that every path
 * reaches:
 *
 *   prologue  the $4790 audit fold with SEVEN ZERO LONGS, then
 *             $400460 = $FF
 *   state < 0
 *   or > 3    straight to the tail; the prologue has still run
 *   state 0   $158AC(1), $4003E2 = 0, $11428, then the pass count
 *             at $4003E4 is bumped and split on
 *   state 1   the timer at $40075A becomes 1
 *   state 2   the full clear, timer 300, then a conditional jingle
 *   state 3   two block copies, timer 200, then $4003DC bit 14
 *             raises the jingle flag for the next pass
 *   tail      $11654, always
 *
 * THE PASS SPLIT AND ITS RE-DISPATCH. $0114DC and $0114E2 are a
 * CMPI.B #7 then a BLE, so the test is a SIGNED byte compare and
 * INCLUSIVE: a count that reaches exactly 7 still takes the under
 * path, and only 8 tips it over. Under, the arm toggles $400394,
 * pulls the pointer that toggle selects out of the $1D364 table
 * into $400446, sets $400396 to 1, and runs $10456 and $16EC6 -
 * with $10504 as well, but ONLY when the master word at $400390 is
 * 1 ($011552). Over, it writes $41 into three bytes of each of two
 * stride-$E2 slots, forces $400392 to 3, clears the count, and
 * JUMPS BACK to the dispatch - so that one call also runs the
 * whole of state 3.
 *
 * The $41 fill writes +$C2, +$C1 then +$C0 of each slot, high to
 * low, and touches nothing else in them.
 *
 * Both callers of the jingle tail read it the same way: $13A98
 * picks from three, the $1EFAA table turns that into a long, and
 * $158AC takes only that long's LOW BYTE ($158AC reads $7(A7)).
 * The flag is cleared afterwards.
 *
 * On the board the cells are the state word $400392, the timer
 * $40075A, the pass count $4003E4, the jingle flag $4003E6,
 * $4003E2, $400460, the toggle $400394, the pointer cell $400446,
 * $400396, the master word $400390, the option word $4003DC, the
 * two slots at $400018, and the five cells at $400000, $400002,
 * $400006, $400008 and $40000A. The tables are $1D364 and $1EFAA,
 * and state 3's two descriptors are $22D26 and $22D32. */
struct sis_11452 {
    uint8_t *mem;
    uint32_t state;    /* $400392, the word dispatched on */
    uint32_t timer;    /* $40075A */
    uint32_t count;    /* $4003E4, the pass count */
    uint32_t jingle;   /* $4003E6 */
    uint32_t e2;       /* $4003E2 */
    uint32_t f460;     /* $400460, the prologue's $FF */
    uint32_t toggle;   /* $400394 */
    uint32_t ptrcell;  /* $400446 */
    uint32_t f396;     /* $400396 */
    uint32_t master;   /* $400390, the word gating $10504 */
    uint32_t opt;      /* $4003DC, bit 14 raises the jingle */
    uint32_t slots;    /* $400018, two slots $E2 apart */
    uint32_t w0;       /* $400000; +2 a word, +6/+8/+A bytes */
    uint32_t ptrtab;   /* $1D364, longs the toggle indexes */
    uint32_t sndtab;   /* $1EFAA, longs the jingle indexes */
    uint32_t copy0;    /* $22D26, state 3's first descriptor */
    uint32_t copy1;    /* $22D32, its second */
    uint32_t snd_dis;  /* sis_sound's disable word */
    uint32_t snd_latch;
    uint32_t qc;       /* sis_qpush's cursor */
    uint32_t qcap;
    uint16_t *rng;     /* $13A98's generator state */
    struct bios_audit *audit;
    struct bios_blit *blit;
    struct sis_lvltable *lvl;
    struct sis_slotreset *reset;
    const struct sis_11428 *clear;
    const struct sis_18cd2 *scatter;
    const struct sis_11ff8 *hs;
    const struct sis_level *level;
    const struct sis_build *build;
    const struct sis_10504 *prep;
    const struct sis_11654 *loader;
    uint32_t row_src;  /* $17044's source */
    uint32_t row_dst;  /* and its destination */
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_11452(const struct sis_11452 *t);

#endif /* SISYPHUS_MACHINE_H */
