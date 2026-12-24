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
#include "boot.h"
#include "respawn.h"
#include "round.h"
#include "slots.h"
#include "sysctl.h"
#include "terrain.h"
#include "text.h"
#include "tile.h"
#include "vblank.h"

/* $12174: clear 2048 longs from `base` - the whole playfield,
 * which is $A00000 on the board. */
void sis_12174(uint32_t base);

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
void sis_12186(uint32_t base);

/* $17044: copy six rows of twenty words from `src` into `dst`,
 * the destination advancing 64 words a row where the source runs
 * straight through. $1705E adds $58 after the twenty words have
 * already moved a0 by $28, which is what makes the row stride
 * $80. On the board the source is $19F04 and the destination
 * $A00116, so this is the status bar. */
void sis_17044(uint32_t src, uint32_t dst);

/* $28C7E: blank the text layer from a row onwards, one cell at a
 * time through bios_tpoke. The row arrives as the low word of a
 * long and $28C84 shifts it left six, so the first cell cleared
 * is row*64 and the last is 1919 - $28C9C compares for
 * INEQUALITY, so a row past 29 would run the counter all the way
 * round rather than stopping. */
void sis_28c7e(uint32_t base, int16_t row);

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

void sis_28580(const struct sis_28580 *t);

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
    uint32_t recs;    /* $4001DC, 31 records at stride 14 */
    uint32_t queue;   /* $4003BC, one terminator byte each */
    uint32_t f3f0;    /* $4003F0, bumped before each build */
    uint32_t f39a;    /* $40039A, raised before the wait */
    /* No `ext`: sis_build no longer takes one. */
    /* No `build`: sis_build takes no table context - all thirteen
     * of its addresses are $26F3E's own operands. */
    const struct sis_bpage *pages;
    uint8_t *list;
    uint16_t *count;
    /* $4003AE, READ PER BUILD rather than carried as a value.
     * $26FC6 reads the cell inside $26F3E, so a context holding a
     * number could only ever hold a stale one - and a board cannot
     * supply a live value from ROM at all. sis_1101e and the
     * vblank already spell it this way, `rd_w(mem, t->opt)`. */
    uint32_t opt_ae;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_28ca6(const struct sis_28ca6 *t);

/* $11428: the clear-down sequence. Waits a frame, clears the
 * palette and the playfield, brings the text layer up with its
 * descriptors, blanks the text from row 0, and resets the object
 * list. */
struct sis_11428 {
    /* No `pal`: sis_palclear takes nothing, like the ROM's $121A6. */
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
/* NO ARGUMENTS, the ROM's own signature: both cells are map
 * constants and every caller named the same pair. */
void sis_18fd0(void);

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
    /* No `lvl`: sis_lvltable takes the level and reads both of its
     * tables from the map, so there is no context to point at. */
    /* No `reset`: sis_slotreset takes nothing and reads all thirteen
     * of its cells from the map, as $10456 carries them. */
    const struct sis_11428 *clear;
    const struct sis_18cd2 *scatter;
    const struct sis_11ff8 *hs;
    const struct sis_levelctx *level;
    const struct sis_build *build;
    const struct sis_10504 *prep;
    const struct sis_11654 *loader;
    uint32_t row_src;  /* $17044's source */
    uint32_t row_dst;  /* and its destination */
    /* The witness for the six sub-contexts above that a board may
     * not have yet. `lvl` and `blit` are not among them: this
     * routine writes through `lvl` rather than calling it, so a
     * null there has no call to decline. */
    struct sis_pending *pend;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_11452(const struct sis_11452 *t);

/* The routines $1101E reaches that are NOT ported yet. Each one is
 * RECORDED rather than called, so an arm that needs one is visibly
 * incomplete instead of quietly wrong. The values are the ROM
 * entry addresses, so a record says plainly what is missing.
 *
 * This is the same witness pattern as bios_stage_blit and
 * sis_stage_access, used for a different reason: there the board's
 * own ROM performs the work, here nothing performs it yet.
 *
 * Six of the seven arms are complete regardless, because most of
 * these answers are discarded - see sis_1101e below for which. */
#define SIS_PEND_4686 0x04686u
#define SIS_PEND_10FCE 0x10FCEu
#define SIS_PEND_118D2 0x118D2u
#define SIS_PEND_11B18 0x11B18u
#define SIS_PEND_16A20 0x16A20u
#define SIS_PEND_18A88 0x18A88u
#define SIS_PEND_28232 0x28232u

/* The six of $10FCE's eleven callees that are not ported, and
 * below them the five that ARE but whose context a given caller
 * may not have filled yet. A null sub-context records the entry
 * address rather than dereferencing it, so a board that cannot
 * yet serve a call is visibly declined in the same way
 * SIS_BOARD_STATES declines an arm. The record therefore means
 * "this call did not happen", whether for want of a port or for
 * want of addresses, and ourboot.rhai reads it either way. */
#define SIS_PEND_13EE6 0x13EE6u
#define SIS_PEND_251DE 0x251DEu
#define SIS_PEND_189E2 0x189E2u
#define SIS_PEND_17230 0x17230u
#define SIS_PEND_1912C 0x1912Cu
#define SIS_PEND_1844A 0x1844Au
/* Ported; recorded only when this caller has no context yet. */
#define SIS_PEND_158CC 0x158CCu
#define SIS_PEND_1493C 0x1493Cu
#define SIS_PEND_19BAA 0x19BAAu
#define SIS_PEND_12FD0 0x12FD0u
#define SIS_PEND_28624 0x28624u

/* $117B2's five, all ported; recorded when the caller has no
 * context for one yet, the same way $10FCE's are. */
#define SIS_PEND_1464A 0x1464Au
#define SIS_PEND_11452 0x11452u
#define SIS_PEND_1101E 0x1101Eu
#define SIS_PEND_100E0 0x100E0u
#define SIS_PEND_26F3E 0x26F3Eu
/* And $118D2's one, likewise ported. */
#define SIS_PEND_16EC6 0x16EC6u

/* $11452's own sub-contexts. It used to call all seven of these
 * unguarded, which made its context all-or-nothing: a board could not
 * wire setupm at all without wiring the clear-down, the scatter, the
 * high-score pass, the slot reset, the level builder and the whole
 * prep chain in one step. Gated, a partly wired setupm is safe and
 * its gaps are counted like every other decline. */
#define SIS_PEND_11428 0x11428u
#define SIS_PEND_18CD2 0x18CD2u
#define SIS_PEND_11FF8 0x11FF8u
#define SIS_PEND_10504 0x10504u
/* sis_slotreset is role-named and cites no FUN anywhere, so its
 * address comes off the call site: $11544 is `jsr $10456`, two
 * instructions before the $011552 compare the pass arm's comment
 * already quotes. */
#define SIS_PEND_10456 0x10456u
/* The audit fold's BIOS entry, as bios.h names it: the staging
 * record is 36 bytes of writable RAM and .bss has none to spare. */
#define SIS_PEND_2A24 0x02A24u

#define SIS_PEND_MAX 8u

/* `n` counts every record even past the array, so a host vector can
 * assert both what was reached and how many times. */
struct sis_pending {
    uint32_t entry[SIS_PEND_MAX];
    unsigned int n;
};

void sis_pend(struct sis_pending *p, uint32_t entry);

/* $1101E: the master state machine at $400390.
 *
 * Seven arms through a jump table at $011062, bounded SIGNED at
 * $011034 and $01104C - below 0 or above 6 returns having done
 * nothing, since this routine's tail is a bare rts.
 *
 *   0  the frame driver
 *   1  attract: the dereg/kick tests, then the $400392 rotation
 *   2  the end of a game, folding it into the operator audit
 *   3  transition and cleanup, into state 0 or state 6
 *   4  the paced wait, into state 0 or state 2
 *   5  the sound sequence, into state 0
 *   6  the re-entry clear, into state 2
 *
 * WHAT IS COMPLETE AND WHAT IS NOT. Eight of this routine's
 * callees are unported, but most of their answers are thrown away,
 * so only state 4 is genuinely blocked:
 *
 *   state 0  complete; $10FCE's answer is unused
 *   state 1  complete; $28232's and $10FCE's answers are unused
 *   state 2  complete EXCEPT the trailing $11452 call, which runs
 *            only when both $11B18 answers are zero. The state
 *            transition above it is unconditional, so the machine
 *            still advances; the port records both $11B18 calls
 *            and does not make that one.
 *   state 3  complete; $118D2's answer is unused
 *   state 4  NOT COMPLETE. $0111E4 branches on what $16A20 did to
 *            the master word, so the tail cannot be reproduced.
 *            The port does the two cell writes and the wait,
 *            records $16A20, and returns - which leaves the master
 *            word at 4, so the machine re-enters state 4. That is
 *            a dead end until $16A20 lands, and it is deliberate:
 *            a guessed tail would be worse.
 *   state 5  complete, every callee already ported
 *   state 6  complete; $18A88's answer is unused
 *
 * STATE 2 CONTAINS DEAD CODE AND THE PORT OMITS IT. $0112A8 and
 * $0112AA reduce "did the two $4686 answers match" to 0 or 1 with
 * SEQ then NEG.B, and $0112AE compares that against NINE, so the
 * branch is always taken and the block at $0112B6-$0112C8 - which
 * would zero whichever of $4000D4 and $4001B6 is smaller - can
 * never run. Ghidra renders it as `if ((cVar2 == cVar3) == true)`,
 * which reads like a live test. diff_1101e.rhai forces the two
 * answers equal and shows both cells survive. The two $4686 calls
 * are still recorded, because the ROM still makes them.
 *
 * STATE 4 SAVES $400008 BEFORE CLEARING IT and restores that saved
 * byte only on the master-word-zero path. Ghidra hoists the read
 * into the function prologue, which makes it look like something
 * every arm does; it belongs to state 4 alone.
 *
 * TWO BOUNDS THAT ARE INCLUSIVE. State 3's $0113B6 is a CMP.W
 * against 5 with BGE, so a $400394 of exactly 5 still takes
 * $10504 and state 0. State 1's $011188 is a CMP.W against 2 with
 * BGE, so the rotation leaves $400392 alone at 2 and clears it
 * only once it has passed 2.
 *
 * On the board the cells are the master word $400390, the setup
 * word $400392, the timer $40075A, the slot base $400018 (also
 * reached at +$6E, +$BC and +$19E), and the singletons named
 * against each field below. */
struct sis_1101e {
    /* $400390, the word dispatched on, and the base of the run that
     * follows it: the setup machine's own state at +2 ($400392),
     * +4 ($400394), +6 ($400396), +$A ($40039A), +$14 ($4003A4,
     * which picks the audit index) and +$1C ($4003AC). See w6 below
     * for why a run of cells is one field and displacements. */
    uint32_t master;
    uint32_t timer;   /* $40075A */
    uint32_t slots;   /* $400018; +$6E is the stamp, +$BC and
                       * +$19E the two trackball mirrors */
    /* $4003E2, and the run behind it: +2 ($4003E4), +6 ($4003E8),
     * +8 ($4003EA, the attract threshold), +$C ($4003EE, which
     * flavour $11654 ran) and +$E ($4003F0, the frame byte).
     *
     * STILL A FIELD, where $400006 is a symbol, because five other
     * contexts reach cells in this run - sis_10fce's `heart` and
     * sis_1464a's `e2` and `count` among them - and a cell cannot be
     * half migrated: on a board both spellings resolve to the same
     * address, but on a host one is an array and the other is a cell
     * inside `mem`, so the two would silently disagree. The run moves
     * when all of its owners move together. */
    uint32_t f3e2;
    /* $4003A4, $4003AC, $400394, $400396 and $40039A are gone: they
     * are displacements off `master` above. */
    uint32_t f460;    /* $400460 */
    uint32_t f768;    /* $400768 */
    uint32_t t54;     /* $400654, an audit tally */
    uint32_t t56;     /* $400656 */
    uint32_t t58;     /* $400658 */
    uint32_t seed;    /* $1F1C8, the ROM byte state 5 sign-extends */
    uint32_t dereg[3];/* $22A56, $22A62, $22A6E */
    uint32_t snd_dis;
    uint32_t snd_latch;
    uint32_t lvl3;    /* sis_diesound's level byte */
    uint32_t play;    /* $12174's base */
    uint32_t vclear;  /* $12186's base */
    uint32_t text;    /* $28C7E's base */
    struct sis_pending *pend;
    struct bios_audit *audit;
    const struct bios_dereg *dreg;
    const struct bios_state *bios;
    /* No `lvl`: sis_lvltable takes the level and reads both of its
     * tables from the map, so there is no context to point at. */
    /* No `reset`: sis_slotreset takes nothing and reads all thirteen
     * of its cells from the map, as $10456 carries them. */
    /* No `pal`: sis_palclear takes nothing, like the ROM's $121A6. */
    const struct sis_11428 *clear;
    const struct sis_28580 *desc;
    const struct sis_28ca6 *olist;
    const struct sis_levelctx *level;
    const struct sis_build *build;
    const struct sis_10504 *prep;
    const struct sis_11452 *setupm;
    const struct sis_11654 *loader;
    const struct sis_sndpick *sndpick;
    /* Arm 0's whole body, and arm 1's frame-driver tail. */
    const struct sis_10fce *frame;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

/* `restrict` is not decoration. Every store through t->mem may alias
 * *t as far as GCC is concerned, so without it a field is reloaded
 * after each one - three identical loads of t->w6 for three adjacent
 * byte clears. It only pays alongside the shared-base layout above:
 * with a field per cell there was nothing to reuse, and it bought
 * two bytes; with the cells behind one base it buys eighteen. */
void sis_1101e(const struct sis_1101e *restrict t);

/* $10FCE: the per-frame driver, called from the master machine's
 * arm 0 and from arm 1 once the setup word and the master word are
 * both where attract leaves them.
 *
 * IT IS A STRAIGHT LINE AND THAT IS THE WHOLE ROUTINE. Eleven jsr's
 * with two addq.b on $4003F0 among them, no branches, no state of
 * its own, no answer. What it owns is the ORDER:
 *
 *   13EE6  251DE  189E2 [158CC][1493C]  <- bump at $10FEC
 *   17230  1912C [19BAA] 1844A [12FD0]  <- bump at $11010
 *  [28624]
 *
 * with the bracketed five called and the rest still pended.
 *
 * so a port can only get it wrong by calling the wrong thing, in
 * the wrong order, or by moving a bump. diff_10fce.rhai pins all
 * three on the board by breaking at each callee and asserting the
 * return address the jsr pushed, which works whether or not the
 * callee is ported - and seven are not.
 *
 * THE TWO BUMPS ARE NOT INCIDENTAL. $4003F0 is the cell $28788's
 * deadman compares against $4003F2, rebooting the board through
 * sis_deadman after 21 frames with no change, so dropping one would
 * surface as a reset three hundred frames later rather than as a
 * wrong value. The frame pacer $28DEA bumps the same cell once per
 * wait; these two are the rest of the cadence.
 *
 * The flag handed to $158CC is 1 because slots.h records the real
 * residue as the pushed slot's low byte, 0xA4 or 0x20, and says it
 * is always nonzero on this path; sis_158cc takes one flag for both
 * iterations, so 1 stands for nonzero. */
struct sis_10fce {
    uint32_t heart;                   /* $4003F0, bumped twice */
    struct sis_pending *pend;
    /* No `text`: sis_189e2 takes nothing and reads its three cells
     * from the map, so there is no context to wire and nothing to
     * decline - the same move sis_slotreset's field made. */
    const struct sis_158cc *marb;     /* $158CC */
    const struct sis_19baa *pub;      /* $19BAA */
    const struct sis_12fd0 *helper;   /* $12FD0 */
    struct bios_blit *score;          /* $28624's blit witness */
    uint32_t foes;                    /* $401302, the four foe slots */
    const struct sis_foetick *foe;    /* $1493C through $14966 */
    /* NO `acids` AND NO `acid` EITHER. $17234 states the array base as
     * an immediate so sis_acidall reaches it, and struct sis_1725a held
     * one field - a struct sis_acidmove whose four were all callees'
     * own - so there is nothing to wire and nothing to decline. The
     * same shape `.recs` took for $1912C. */
    /* `.recs` STOOD HERE for $1912C and is gone with struct
     * sis_1912c: that routine takes no context, so there was nothing
     * for a board to wire and nothing to decline. */
    const struct sis_1844a *wave;     /* $1844A */
    const struct sis_251de *sup;      /* $251DE */
    const struct sis_13ee6 *scroll;   /* $13EE6 */
};

void sis_10fce(const struct sis_10fce *t);

/* The unported routines $1464A reaches. All three have their
 * answers discarded, so the port is complete without them. */
#define SIS_PEND_4420 0x04420u
#define SIS_PEND_428E 0x0428Eu
#define SIS_PEND_11AD8 0x11AD8u

/* $11AD8 hands the BIOS service at $01B4 one stride-8 entry of
 * the $1EEA0 table at a time, from the index its argument gives
 * up to 9. $428E is not ported, so the calls are WITNESSED here
 * rather than performed, the way bios_stage_blit witnesses a
 * blit: the board's BIOS does the work.
 *
 * `n` counts every call, including any past the array, so a
 * fixture can see an argument that should have been rejected.
 * The counter is a BYTE compared against 10 and starts from the
 * argument, so an index past 9 does NOT clamp - it counts up
 * through 255 and wraps before it matches. */
struct sis_428e_calls {
    uint32_t idx[10];
    uint32_t ptr[10];
    unsigned int n;
};

void sis_11ad8(uint32_t tab, int8_t first, struct sis_428e_calls *stage);

/* Round reset (FUN_0001A236): clear the level word and the idx
 * access argument, set the fixed access argument to 1, point
 * sis_lvlrec at the level directory's entry for that level, then run
 * four calls in order.
 *
 * THE DIRECTORY INDEX IS ALWAYS ZERO and the ROM computes it anyway:
 * $1A24C re-reads the level word $1A238 has just cleared, sign
 * extends it, scales by four and adds $2BE00. The port keeps the
 * read rather than folding it to a constant, so the shape stays the
 * ROM's.
 *
 * ONE ARGUMENT SERVES FOUR CALLS. $1A266 pushes a single zero
 * and $1A280 pops it once, so the three calls after $28C7E see
 * that same long at their own sp+4; only $28C7E reads it. */
struct sis_1a236 {
    /* No `state`, `f662`, `f664`, `f474` or `table`: three of those
     * names were an address with the prefix chopped off, and all five
     * are map cells the routine reaches where the ROM reaches them -
     * sis_level, sis_access_idx_arg, sis_access_fixed_arg, sis_lvlrec
     * and sis_level_dir. */
    uint32_t textbase;  /* $28C7E's text layer */
    uint32_t play;      /* $12174's playfield */
    uint16_t *playw;    /* $16F6C's playfield words */
    const struct sis_tilemem *tiles;
    /* No `paint`: struct sis_paintreq's four fields were two map cells
     * and two instruction literals, and sis_16f6c reads all four. */
    struct sis_tablecopy *copy;
};

void sis_1a236(const struct sis_1a236 *t);

/* $1464A: the one-shot cold-boot init. Single caller, $117B2.
 *
 * A long prologue of cell writes, a two-record pass over the
 * player slots AND the marble records, the interrupt unmask, a
 * three-way branch on $40000E, two frame-paced drains, the coin
 * and credit read, and the high-score check.
 *
 * THE THREE-WAY BRANCH ON $40000E ($01477A and $014794):
 *
 *   negative  everything from $01477E to $0147FE is skipped, so
 *             the master word keeps whatever it had
 *   zero      the full path: $28580 and the $22A1A registration,
 *             then the drain, then the $22A1A deregistration
 *   positive  the master word is still cleared and $26B2A still
 *             runs, but the registration and the deregistration
 *             are both skipped
 *
 * THE SECOND DRAIN DOES NOT TERMINATE ON ITS OWN, and a caller has
 * to know this. $014836 waits a frame, decrements $4003B8, and
 * when ITS OWN decrement reaches zero calls $100E0 - which re-arms
 * $4003B8 to 300. So the countdown it performs can never end it.
 * The exit at $014842 is taken only when the cell is ALREADY zero
 * after the wait, which on a running board means the VBLANK
 * handler brought it there; bios.h's note that "$100E0 arms it at
 * 300 and something counts down" is describing that handler, and
 * this loop races it.
 *
 * Modelled faithfully, loop and all. A HOST CALLER MUST THEREFORE
 * SUPPLY A FRAME WAIT THAT DECREMENTS $4003B8, or stage the cell
 * at zero to skip the block, otherwise this does not return. The
 * board needs nothing extra.
 *
 * THE TWO HIGH-SCORE CHECKS ARE EXCLUSIVE, not sequential. $014900
 * is a BRA past the second pair, so an empty first record runs
 * $11AD8(0) and goes straight to the sound; only an OCCUPIED first
 * record leads to $41C8(4) and a possible $11AD8(4).
 *
 * THE FRAME BYTE IS BUMPED THREE TIMES on every path: $014768,
 * $01488E between the two counter reads, and $014920.
 *
 * $4003A2 is stamped $FF early at $0146DC and cleared again at
 * $0147C2 - which is inside the state-0 block, so on the negative
 * path it keeps the $FF.
 *
 * The counter answers drive real branches, which is why $40D8 is
 * modelled: counter $B masked to a BYTE goes to $4003DE, and $E0
 * or over - a SIGNED word compare at $014876 - forces both
 * $4003EA and $4003DE to -1 while under it the cell keeps only its
 * low two bits. Counter $C goes to $4003DC, and bit 15 set strips
 * that bit and then makes the two staged calls.
 *
 * The hardware cells are fields rather than constants: on the
 * board they are $800000 and $820000 for the mirrors and $880000
 * for the watchdog, which no host image could hold at their real
 * addresses. */
struct sis_1464a {
    uint32_t w0;       /* $400000 */
    uint32_t w2;       /* $400002 */
    uint32_t w6;       /* $400006 */
    uint32_t w8;       /* $400008 */
    uint32_t wa;       /* $40000A */
    uint32_t we;       /* $40000E, the byte branched on */
    uint32_t mirror0;  /* $800000 */
    uint32_t mirror1;  /* $820000 */
    uint32_t wdog;     /* $880000, cleared twice */
    uint32_t slots;    /* $400018, two records $E2 apart */
    uint32_t marb;     /* $4009A4, two records $7C apart */
    uint32_t master;   /* $400390 */
    uint32_t f396;
    uint32_t f39c;
    uint32_t f39e;     /* armed at $1E; +2 and +4 cleared */
    uint32_t f3a8;
    uint32_t f3aa;
    uint32_t f3ac;     /* the first drain watches its low two bits */
    uint32_t f3b2;
    uint32_t f3b4;
    uint32_t f3b8;     /* the second drain's countdown */
    uint32_t f3dc;
    uint32_t f3de;
    uint32_t f3e2;
    uint32_t f3e6;
    uint32_t f3ea;
    uint32_t f3ee;
    uint32_t f3f0;
    uint32_t f408;     /* set to the address in f408val */
    uint32_t f408val;  /* $40040C on the board */
    uint32_t f45c;
    uint32_t f45e;
    uint32_t f460;
    uint32_t desc0;    /* $22A1A, the state-0 registration */
    uint32_t desc1;    /* $228E2, the drain's registration */
    uint32_t snd_dis;
    uint32_t snd_latch;
    uint32_t bios_ctl; /* bios_hiscore's control long */
    uint32_t bios_rec; /* and its scratch record */
    struct sis_pending *pend;
    struct bios_blit *blit;
    struct bios_vmode *vstage;
    const struct bios_reg *reg;
    const struct bios_dereg *dreg;
    const struct bios_counter *ctr;
    /* No `lvl`: sis_lvltable takes the level and reads both of its
     * tables from the map, so there is no context to point at. */
    /* No `arms`: sis_armreset takes nothing - every base is one
     * of $10392's own immediates. */
    /* No `pal`: sis_palclear takes nothing, like the ROM's $121A6. */
    const struct sis_28580 *desc;
    const struct sis_boot *boot;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_1464a(const struct sis_1464a *t);

/* The three $080000 accessors (FUN_0002FF28, FUN_0002FF40 and
 * FUN_0002FFB8).
 *
 * THEY ARE NOT BANK SWITCHERS and the name they used to carry said
 * they were, which cost real time: a reader took `sis_stage_bank` at
 * its word and concluded that a per-level byte handed to $2FFB8
 * selected part of that ROM, then wrote it into
 * docs/level-format.md. Nothing in this port switches anything. The
 * $08xxxx region is the hardware's and the emulator's business and is
 * transparent here, which the paragraph below has always said - so the
 * names now agree with it, and with the SIS_ACCESS_* entries they are
 * recorded under.
 *
 * THEY EXIST FOR THEIR ADDRESSES, NOT THEIR DATA. Each touches
 * the window at $080000, and on the board the touch is the
 * point: the destination of the two word copies is not RAM, so
 * nothing lands there, and the word $2FFB8 answers comes out of
 * a part of the image that holds nothing. To this port they are
 * what the 68010 sees - two ordinary word moves and two
 * ordinary reads - and that is all they are modeled as.
 *
 * $2FF28 copies the word at `src` to `dst`. $2FF40 copies it to
 * `dst` plus twice its argument. Both save and restore A2,
 * which in C is nothing at all; it is noted because it is the
 * only thing a caller of either can observe.
 *
 * $2FFB8 masks interrupts, reads `window`, and answers the word
 * at `table` plus 32 times its argument. The mask and its
 * restore are not modeled: there is no interrupt state here to
 * mask. ITS INDEX IS A WORD - the argument is shifted left five
 * in a long but used as the low word of it - so the index wraps
 * every $800 arguments instead of running off the table, and a
 * large or negative argument reaches backwards. */
/* THE WINDOW ADDRESSES ARE INSTRUCTION LITERALS IN THE ROM, so
 * they are constants here too and there is no context to pass.
 * $2FF2E and $2FF46 both `lea $00087A28.l,A1`, $2FF34 and $2FF4C
 * both `lea $00087A48.l,A2`; $2BC68 reads $080000 absolute, $2BC74
 * $086984, and $2BCB4 adds $80080. struct sis_accesscopy and
 * struct sis_2bc5c held exactly those values in every instance
 * board.c and board_rsp.c ever built, and only the host fixture
 * varied them.
 *
 * IT MATTERS THAT THEY ARE CONSTANTS. Taken from a struct they
 * compile to address-register indirect, which means loading the
 * fields BETWEEN the window accesses and stretching the
 * interrupt-masked region; as constants GCC emits the ROM's own
 * `move.w ($080000).l`, with no other bus traffic in between. */
#define SIS_SLAP_WINDOW 0x080000u  /* $2BC68 */
#define SIS_SLAP_ALT 0x086984u     /* $2BC74 */
#define SIS_SLAP_TABLE 0x080080u   /* $2BCB4 */
#define SIS_SLAP_SRC 0x087A28u     /* $2FF2E, $2FF46 */
#define SIS_SLAP_DST 0x087A48u     /* $2FF34, $2FF4C */

struct sis_accessword {
    uint32_t window;  /* $080000, read and discarded */
    uint32_t table;   /* $80080 */
};

void sis_2ff28(void);
void sis_2ff40(int16_t sel);
uint16_t sis_2ffb8(const struct sis_accessword *t, int16_t sel);

/* The scroll driver (FUN_00013EE6): two halves. The first
 * paints a tile row when `rowreq` asks for one; the second
 * picks a scroll step from where the players are and moves the
 * camera.
 *
 * THE ACCUMULATOR INVERTS ON STATE 4. A `state` of 4 seeds the
 * slot scan at $9000 and keeps the LARGEST slot word; every
 * other state seeds $7000 and keeps the SMALLEST. $9000 is
 * negative as a word, so each seed is unreachable in the
 * direction its scan runs, which is what makes it a seed.
 *
 * THE STEP IS A RAMP off `tab`: step bytes 1, 2 and 4 at +0,
 * +2 and +4, and thresholds at +6, +8, +$A and +$C, which on
 * the board are 72, 168, 16 and 48. Going up, past 72-48 takes
 * step 4 and past 72-16 takes 2; going down it is 48+168 and
 * 16+168.
 *
 * 72 TO 168 IS A DEAD BAND. An accumulator landing inside it
 * picks no step at all and the camera holds. That is not an
 * early return - the scan ran - it is the selection declining,
 * and an already-armed frame still drifts through it.
 *
 * `total` AND `h97e` ARE ONE CELL. $40097C is a long whose low
 * half IS the word at $40097E, so the "did the camera move"
 * test compares a word against the long containing it. Both
 * fields name the same storage on the board and staging them
 * apart is impossible.
 *
 * TWO SEPARATE EARLY RETURNS. A non-zero low three bits of
 * `gate` returns only when `armed` is ALSO clear; an unmoved
 * accumulator returns, again only when `armed` is clear.
 *
 * A null `trans` DECLINES the $144E4 transition and counts it,
 * and a null `tiles` declines the paint half's decode the same
 * way. */
struct sis_13ee6_calls {
    unsigned int trans;
    unsigned int paint;
};

struct sis_13ee6 {
    uint32_t step;     /* $40000A, the step byte */
    uint32_t dir;      /* $400004, the direction byte */
    uint32_t pendw;    /* $40000C, the latched target word */
    uint32_t scroll;   /* $400000 */
    uint32_t total;    /* $40097C, whose low half is h97e */
    uint32_t h97e;     /* $40097E */
    uint32_t gate;     /* $400010 */
    uint32_t armed;    /* $400008 */
    uint32_t rowreq;   /* $400006 */
    uint32_t state;    /* $400394 */
    uint32_t nplay;    /* $400396 */
    uint32_t slots;    /* $400018, stride $E2 */
    uint32_t pib;      /* $400474, a pointer cell */
    uint32_t tab;      /* $1F1CA, steps then thresholds */
    /* No `bank_in` or `bank_out`: $400664 and $400662 are the two
     * access arguments, sis_access_fixed_arg and sis_access_idx_arg,
     * and this was their fourth and fifth name. Neither selects a
     * bank - see the note at the head of terrain.h. */
    uint32_t rowbuf;   /* $400706, the row the paint half builds */
    /* The same row as a word pointer, because the decoder wants
     * one and casting the byte base through void is the thing
     * clang-tidy rightly refuses. The two must name one row. */
    uint16_t *rowbufp;
    /* `cur974` and `cur978` STOOD HERE and are gone. They carried
     * $400974 and $400978 - sis_draw_rec and sis_drawn_frame - and
     * board_rsp.c assigned both, but NO ROUTINE EVER READ EITHER. They
     * were named for their addresses, which is the shape a dead field
     * takes: nothing could say what they were for because nothing used
     * them. The two routines that do read those globals, $13EE6 and
     * $1344C, reach them absolutely, as the ROM does. */
    uint32_t hdr;      /* $2BE14, the level-6 header cell */
    uint32_t bits;     /* $800E4, the tile bit base */
    uint32_t pens;     /* $2BE18, the pen base */
    uint32_t vram;     /* $A00000 */
    const struct sis_accessword *bank;
    const struct sis_tilemem *tiles;
    const struct sis_144e4 *trans;
    struct sis_13ee6_calls *calls;
};

void sis_13ee6(const struct sis_13ee6 *t);

/* The bonus tally (FUN_00018A88): for each finished player,
 * clear the text layer, paint two fixed strings, format the
 * score and the play count with their thousands, work out a
 * bonus, and drain that bonus into the player's own total 250 at
 * a time, redrawing and pausing on every step.
 *
 * THE BONUS IS $4E20 PLUS THE SCORE'S THOUSANDS LESS THE PLAY
 * COUNT'S, both clamped first - the score at $63, the count at
 * $14 - so it is always a multiple of 1000. That is why the
 * 250-at-a-time drain always lands exactly on zero: the short
 * last step that would overshoot is unreachable from any state.
 *
 * THE TWO ATTRIBUTES ARE SWAPPED BY +0x19, not chosen by it. One
 * is $1400 when that byte is set and $1000 when clear; the other
 * is the opposite. Every call downstream takes one or the other,
 * so getting the pair backwards mis-colors the whole screen
 * rather than one field.
 *
 * THE HEARTBEAT IS BUMPED FOUR TIMES PER PLAYER and once before
 * the walk. That is not decoration: the tally takes seconds, and
 * $28788's deadman fires on a heartbeat that stops moving.
 *
 * THE DRAIN SUBTRACTS BEFORE IT CREDITS and credits the full 250
 * whatever is left. */
struct sis_18a88 {
    uint32_t slots;     /* $400018, stride $E2 */
    uint32_t nplay;     /* $400396 */
    uint32_t heart;     /* $4003F0 */
    uint32_t rounds;    /* $400658 */
    uint32_t strtab;    /* $1EEF0, a string pointer per player */
    uint32_t desc_a;    /* $22B0A, glyph-blitted first */
    uint32_t desc_b;    /* $22AAA, word-blitted */
    uint32_t desc_c;    /* $22AF2 */
    uint32_t desc_d;    /* $22AFE */
    uint32_t textbase;  /* $28C7E's layer */
    uint32_t accflag;
    const struct sis_18cd2 *scatter;
    const struct sis_textblit *text;
    struct bios_blit *blit;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    const volatile uint8_t *master;
};

void sis_18a88(const struct sis_18a88 *t);

/* The final score display (FUN_000118D2): paint the color RAM
 * one way, walk the player slots formatting each finished
 * player's score, wait, ring a sound picked by level, rebuild
 * the terrain for a level under 6, walk the slots AGAIN to bank
 * the scores, and repaint the color RAM a different way.
 *
 * THE TWO COLOR PASSES ARE NOT INVERSES. The first clears
 * +$00, +$08, +$3A, +$10 and +$18 and sets four others; the
 * second sets all five of those and clears the two the first
 * set. +$16 and +$1E belong to the first pass only, +$06 and
 * +$0E to the second.
 *
 * ONLY A +0x18 OF 3 COUNTS; a slot in any other state is skipped
 * whole, in both walks.
 *
 * THE SCORE IS CLAMPED AT $63 AND THEN SCALED BY $64, so the
 * most that can be shown is 9900 and a +0x6A of $64 shows as
 * 9900 rather than 10000.
 *
 * THE SCORE IS CARRIED BETWEEN THE WALKS, not re-read: the
 * second walk banks the same long the first computed, so a +0x6A
 * that changes in between makes no difference.
 *
 * THE LOOP BOUND IS A `bne`, not a less-than, against the player
 * count - and the ROM's two stack locals hold exactly two
 * scores, so a count above 2 would have it writing past its own
 * frame. The port keeps the compare and DECLINES the overrun,
 * holding scores for two and leaving a third player's banked
 * value at zero. That is the one place this is deliberately not
 * the ROM. */
struct sis_118d2 {
    uint32_t cram;      /* $B00000 */
    uint32_t slots;     /* $400018, stride $E2 */
    uint32_t nplay;     /* $400396 */
    uint32_t level;     /* $400394 */
    uint32_t coltab;    /* $1D36E, a byte per player */
    uint32_t sndtab;    /* $1EF92, a long per level */
    uint32_t desc0;     /* $22B82, player 0's descriptor */
    uint32_t desc1;     /* $22B9A, player 1's */
    uint32_t snd_dis;
    uint32_t snd_latch;
    uint32_t accflag;   /* $28608's flag byte */
    struct bios_blit *blit;
    const struct sis_textblit *text;
    const struct sis_levelctx *lvl;
    const struct sis_build *build;
    struct sis_pending *pend;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
    const volatile uint8_t *master;
};

void sis_118d2(const struct sis_118d2 *t);

/* The main loop (FUN_000117B2): the cartridge's top level. A
 * prologue clears three bytes, runs the cold boot and arms both
 * state words; then a body runs forever.
 *
 * IT IS AN INFINITE LOOP, so the port splits it: `sis_117b2_boot`
 * is the prologue, `sis_117b2_frame` one pass of the body, and
 * `sis_117b2` is the ROM's own shape - boot, then frame forever.
 * A routine that never returns cannot be a host vector, and the
 * board differential is entered the same two ways.
 *
 * THREE COUNTDOWNS, ALL OFF BY ONE IN DIFFERENT WAYS:
 *
 *   `snd`        a WORD tested before and after. Already
 *                negative and it is left alone; the step ONTO
 *                -1 fires sound $13 and sets bit 2 of `flags`.
 *   boot->flag   a BYTE. The step onto zero bumps boot->count,
 *                and when it is ALREADY zero the coin path runs
 *                instead - these are different branches, not
 *                two readings of one.
 *   boot->timer  a word that calls $100E0 only on the step that
 *                lands it on zero, not on every step.
 *
 * boot->count IS COMPARED SIGNED AGAINST 8 with a `ble`, so 8
 * does not trip it and 9 does.
 *
 * THE COIN PATH BRANCHES ON THE SOUND CALL'S ANSWER: a latched
 * request sets boot->flag to 4, a SUPPRESSED one bumps
 * boot->count. sis_sound reports exactly that, so the branch is
 * its return value and not a second test.
 *
 * THE FRAME WAIT RUNS TWICE when `c16` is clear and once when it
 * is set, with `f39a` set between the two.
 *
 * Each sub-context may be null, in which case the call is
 * RECORDED rather than made - the same witness sis_10fce uses,
 * for the same reason: a board that cannot serve a call yet is
 * visibly declined instead of quietly skipped. */
struct sis_117b2 {
    uint32_t f3f4;
    uint32_t f3f2;
    uint32_t heart;    /* $4003F0 */
    uint32_t attract;  /* $400390 */
    uint32_t f3e4;
    uint32_t round;    /* $400394 */
    uint32_t f392;
    uint32_t c16;      /* $400016 */
    uint32_t c14;      /* $400014 */
    uint32_t snd;      /* $400768 */
    uint32_t flags;    /* $40076A */
    uint32_t coin;     /* $400010 */
    uint32_t f39a;     /* $40039A */
    uint32_t snd_dis;
    uint32_t snd_latch;
    uint32_t opt;      /* the builder's option word */
    uint32_t buildb;   /* and its no-sort byte */
    const struct sis_boot *boot;
    const struct sis_1464a *cold;
    const struct sis_11452 *setup;
    const struct sis_1101e *master;
    struct bios_vmode *vstage;
    /* No `bt`: sis_build takes no table context. */
    /* No `xt`: sis_build no longer takes one. */
    const struct sis_bpage *pg;
    uint8_t *list;
    uint16_t *count;
    uint16_t *rand_state;
    struct sis_pending *pend;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_117b2_boot(const struct sis_117b2 *t);
void sis_117b2_frame(const struct sis_117b2 *t);

/* The motion-object reset (FUN_0001A286): blank the text layer,
 * copy the fixed table, blit two descriptors, clear a pair of
 * cells reached through the BIOS pointer table, wait one frame,
 * and write 36 fixed words into motion-object RAM.
 *
 * NOTHING CALLS IT. The routine is unreachable in the ROM, so
 * there is no caller to take a context from and no frame in
 * which it normally runs.
 *
 * THE 36 WRITES ARE FOUR PROGRESSIONS, not a table: the ROM
 * spells every one out as an immediate move, but the values run
 * $400 by $200, a constant $1401, $1 by $800, and 1 through 7 -
 * with the LAST of those REPEATING 7 instead of reaching 8,
 * which is where a loop written the obvious way goes wrong.
 *
 * TWO CELLS COME THROUGH THE BIOS POINTER TABLE. `cell1d8` and
 * `cell1dc` are not trampolines but pointers, holding $400008
 * and $40000A, and it is the words at those addresses that get
 * cleared.
 *
 * IT BRACKETS ITS BODY WITH THE SAME SWITCH BIT, READ TWO WAYS.
 * The entry spin waits for bit 0 of `sw` to be SET and the tail
 * spins WHILE it is set, so on an idle board - where the bit
 * reads set - the body runs straight through and the routine
 * then never returns until the bit clears.
 *
 * `frames` is the counter long the VBLANK handler bumps, read
 * through volatile a byte at a time: the wait ends when it
 * CHANGES, not when it reaches anything. */
struct sis_1a286 {
    volatile uint8_t *sw;      /* $F60001, bit 0 */
    volatile uint8_t *frames;  /* $401FF8, four bytes big-endian */
    uint32_t cell1d8;
    uint32_t cell1dc;
    uint32_t latch;    /* $860000, cleared before the writes */
    uint32_t mob;      /* $A02000, the constant */
    uint32_t mobx;     /* $A02100, by $200 */
    uint32_t mobc;     /* $A02080, by $800 */
    uint32_t moby;     /* $A02180, 1 through 7 then 7 */
    uint32_t slip;     /* $A00A20, by $1000 on a stride of 8 */
    uint32_t textbase; /* $28C7E's text layer */
    uint32_t desc0;    /* $22A9E, blitted first */
    uint32_t desc1;    /* $22906 */
    struct bios_blit *blit;
    struct sis_tablecopy *copy;
};

void sis_1a286(const struct sis_1a286 *t);

/* The access sequencer (FUN_0002BC5C): one flag word in,
 * one word out. It masks interrupts, reads the window at
 * `window` and `alt` in an order the flag bits choose, hands
 * bits 2 and 3 to $2FF40 when bit 4 is set, reads `table` plus
 * bits 5 and 6, and unmasks on the way out.
 *
 * BITS 0, 1 AND 7 EACH ADD A READ AND NOTHING ELSE. On the
 * board the read is the point; from C nothing can witness it,
 * here or in any test. They are modeled because the ROM does
 * them.
 *
 * IT RETURNS AT LEVEL 0, NOT THE LEVEL IT WAS CALLED AT: the
 * tail is a plain `move #$2000,SR`, so a caller at level 7 is
 * handed back an unmasked machine. $2FFB8 two routines along
 * does the opposite and puts the entry level back.
 *
 * $2FF40's ARGUMENT IS BITS 2 AND 3 SHIFTED DOWN, not the flag
 * word. */

/* THE FLAG WORD COMES FIRST because it is the ROM's only
 * argument - `move.w (0xa,SP),D2w` reads the low word of one
 * stack long - and an A/B row compares arguments positionally. */
uint16_t sis_2bc5c(int16_t flags);

#endif /* SISYPHUS_MACHINE_H */
