/* Sisyphus board wiring: the real cartridge addresses.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every ported routine takes its state as mem-offset fields so a
 * host fixture can place things where it likes. This file is the
 * one place that fills those fields in with the addresses the
 * BOARD actually uses, so that main() can run the port rather than
 * only the tests running it.
 *
 * The base pointer is NULL and the offsets are absolute, which is
 * what makes a single image span work RAM at $400000, cartridge
 * ROM at $010000, BIOS ROM below $008000, the palette at $B00000
 * and video at $A00000 all at once. The test fixtures do the same
 * thing with an image based at zero; here the image is the machine.
 *
 * Nearly every context is `const` and therefore lives in ROM. That
 * is deliberate: work RAM is 8 KB shared with the BIOS and the game
 * needs almost all of it, so the port cannot afford to keep its
 * address tables there. Only the records a routine writes through
 * are in RAM, and sys1.ld puts those above the record block at
 * $401C48.
 */
#ifndef SISYPHUS_BOARD_H
#define SISYPHUS_BOARD_H

#include "machine.h"
#include "memmap.h"

/* The $19E42/$264AA-kind-3 sight tables, as ONE OBJECT in
 * boardsight.c rather than the macro this used to be. Three
 * contexts read the same twenty addresses; sharing the text wrote
 * them into each one and put three copies in the image, so
 * dchain.h takes the field by pointer now and they share this. */
extern const struct sis_sight sis_board_sight;

/* The $19BAA ground table, as ONE OBJECT in boardrespawn.c. Two images
 * read it and it used to be written twice - embedded in board_19baa
 * and copied into rom3.c - so dchain.h takes the member by pointer
 * now. See that file for why sharing costs the window nothing. */
extern const struct sis_respawn sis_board_respawn;

/* STILL MACROS, AND THEY SHOULD NOT BE - named here so the next
 * reader finds the list rather than the symptom. sis_ext_tables and
 * the pen-init shape are CONSTANTS, so the thing to share is an
 * object, and board_rsp.c already proves it: board_ext is a const
 * that one context points AT. These two stayed text because the same
 * structs are embedded BY VALUE at three other sites, which is the
 * same cascade sis_board_sight and sis_board_respawn have already
 * come out of - sight first, then respawn, these two next. They moved
 * here only because boardrespawn.c needs them to initialize, and
 * moving text is neither better nor worse than leaving it. */
/* The $18E6C spawn tables, as board_spawn in board.c carries
 * them. Duplicated here because that const is file-static and
 * this TU links into .text_c. */
#define BOARD_SPAWN_BOX                                                 \
    {                                                                   \
        .eff6 = SIS_EXTAB_T1_ADDR, .effe = SIS_EXTAB_T2_ADDR,           \
        .f006 = SIS_EXTAB_T4_ADDR, .f07a = SIS_EXTAB_T0E_ADDR,          \
        .f096 = SIS_EXTAB_T789_ADDR, .f0ba = SIS_EXTAB_T0F_ADDR,        \
        .f016 = SIS_DRIVETAB_ADDR,                                      \
        .w1658 = SIS_CELLS_ADDR + 0xBB8u, .w098c = SIS_HUDREC_ADDR      \
    }

/* The $13334 publish-request emitter tables ($1D06A shapes). */
#define BOARD_EMIT                                                      \
    {                                                                   \
        .map = 0x24E1Au, /* $1D086 */                                   \
        .col = 0x24C98u, /* $1D0A6 */                                   \
        .row = 0x24C7Au, /* $1D0C8 */                                   \
        .w0 = 0x24D10u, /* $1D0E4 A4 */                                  \
        .w1 = 0x24CC4u, /* $1D0F2 D2 */                                 \
        .w2 = 0x24D5Cu, /* $1D0FE row 0 */                              \
        .w3a = 0x24DA8u, /* $1D132 row 1 */                             \
        .w3b = 0x24DCEu, /* $1D166 row 2 */                              \
        .w3c = 0x24DF4u, /* $1D19A row 3 */                             \
        .welse = 0x24D36u, /* $1D1AC else */                            \
        .w3e = 0x24CEAu, /* $1D1BC else */                              \
        .w3f = 0x24D82u, /* $1D1CC else */                              \
        .buf = 0x40076Eu /* $1D0BC output cursor */                      \
    }

/* The $13334 publish-request tables, as boardrespawn.c carries
 * them. Here for the same reason BOARD_EMIT and BOARD_SPAWN_BOX
 * are: the const that held them is file-static and more than one
 * TU needs the same addresses. */
#define BOARD_PUBREQ                                                    \
    {                                                                   \
        .disp = SIS_DISPBLOCK_ADDR + 0x16u,                             \
        .req970 = 0x400970u, /* $13380 */                               \
        .req974 = 0x400974u, /* $13388 */                               \
        .h97e = 0x40097Eu,   /* $133B2 */                               \
        /* $26B6A's cursor and $26B76's clamp, as the map's run. */     \
        .q = SIS_DISPQ_ADDR,                                            \
        .qcap = SIS_DISPQ_ADDR + 7u,                                    \
        .aw = 0x1DF18u,      /* $1342E award map */                     \
        .p92 = 0x21192u,     /* $13418 identity */                      \
        .emit = BOARD_EMIT                                              \
    }

/* The $12896 script interpreter's tables. */
#define BOARD_SCRIPT                                                    \
    {                                                                   \
        .rom0 = 0x20C14u,   /* $12954 anim base */                      \
        .dis = 0x4003B8u,                                               \
        .latch = 0x401C48u, /* our stand-in sound latch */              \
        .cnt75c = 0x40075Cu, /* $129D6 flavor-6 */                      \
        .clr75e = 0x40075Eu, /* $129D0 */                               \
        /* Never read in script.c; display convention. */               \
        .disp = SIS_DISPBLOCK_ADDR + 0x16u,                             \
        .base = 0x400018u,  /* $12AE6 */                                \
        .nslots = 0x400396u, /* $12B4C */                               \
        .stab = 0x1EF5Au,   /* $12D1C opcode $12 */                     \
        .w44a = 0x40044Au,  /* $129F0 flavor-3 */                       \
        .w456 = 0x400456u,  /* $129FA */                                \
        .w44e = 0x40044Eu,  /* $12A02 */                                \
        .w458 = 0x400458u,  /* $12A0C */                                \
        .w452 = 0x400452u,  /* $12A14 */                                \
        .w45a = 0x40045Au,  /* $12A1E */                                \
        .pub = BOARD_PUBREQ,                                            \
        .spawn = {.ext = BOARD_SPAWN_BOX,                               \
                  .q = 0x4003BCu,                                       \
                  .qend = 0x4003DBu,                                    \
                  .spawn = 0x4001DCu,                                   \
                  .send = 0x40038Eu,                                    \
                  .btab = 0x1F0E2u}                                     \
    }

/* $13068's own eight cells, every one read off its entry: the
 * THREE COUNTDOWN PAIRS it steps - a byte that counts down and a
 * long it advances by four when the byte reaches zero - plus the
 * flag and the word. Verified as immediates rather than inferred
 * from the field names, which name their addresses because what
 * the cells are FOR is not established. */
#define BOARD_DRIVE(base)                                               \
    {                                                                   \
        .mem = (base),                                                  \
        .c456 = 0x400456u, /* $13070 `movea.l #0x400456,A3` */          \
        .p44a = 0x40044Au, /* $13076 */                                 \
        .c458 = 0x400458u, /* $130D6 */                                 \
        .p44e = 0x40044Eu, /* $130EC */                                 \
        .c45a = 0x40045Au, /* $1310C */                                 \
        .p452 = 0x400452u, /* $13122 */                                 \
        .f75e = 0x40075Eu, /* $13252 */                                 \
        .w45c = 0x40045Cu, /* $13272 */                                 \
        .pub = BOARD_PUBREQ,                                            \
        .scr = BOARD_SCRIPT                                             \
    }

/* NOT YET ENABLED, and the reason is concrete rather than a
 * worry: $1464A reads cartridge-ROM DATA TABLES that our image
 * does not carry. $26B2A walks a table of $C3 destination
 * pointers at $20534, which in the real ROM holds $B00400,
 * $B00402, ... into the palette; in our image that address holds
 * our own compiled code, so the first pointer read is $7004B0AE
 * and the write through it faults into the BIOS. check-ourboot
 * catches it as "at frame 600 the PC is $852, outside the
 * cartridge".
 *
 * The same applies to $1FC10 and $1FBD0 (also $26B2A), $10072 and
 * $1006F (the config bytes), and the $22A1A and $228E2
 * descriptors that bios_dereg dereferences.
 *
 * tools/dualrun.py already measures what has to be placed: 54713
 * bytes in seven runs, at the addresses the ROM put them, leaving
 * 76359 for our 72744 bytes of code. It fits, but only once the
 * code is laid out around the runs rather than through them.
 *
 * Everything below is correct and compiled; flip this to 1 when
 * the extents are in the image. */
#define SIS_BOARD_WIRED 1

/* The cartridge entry prologue, $100A8: the cell writes the real
 * entry makes before it reaches the cold boot. crt0 calls this
 * before main, and passes the stack pointer because C cannot read
 * it. Without it $1464A takes its state-0 path and never returns -
 * see board.c and project-sisyphus-main-loop-never-runs-qwjx. */
void sis_board_entry(uint32_t sp);

/* Run the master state machine $1101E once, as the real ROM's
 * per-frame path does. Call it from the frame loop, after the wait.
 *
 * It does NOT simply call sis_1101e: see SIS_BOARD_STATES in
 * board.c. Only the master states whose whole reachable context is
 * wired are dispatched; any other is recorded in sis_board_unwired
 * and skipped, so an arm we cannot serve yet is visibly declined
 * rather than a NULL dereference. */
void sis_board_frame(void);

/* The master word as sis_board_frame last saw it, and the gate's
 * tally: the last state it declined and how many frames it declined
 * one. A boot that stays inside the wired states leaves
 * sis_board_unwired_n at zero, which check-ourboot asserts. */
extern volatile uint16_t sis_board_state;
extern volatile uint16_t sis_board_unwired;
extern volatile uint32_t sis_board_unwired_n;

/* The frame wait for main's loop, on the board's own pacer cells
 * rather than main.c's bytes: the heartbeat $4003F0 that $28788's
 * deadman watches is bumped by the pacer, so whoever is doing the
 * waiting has to bump it. See board.c. */
void sis_board_pace(void);

/* The VBLANK body, called from crt0's handler. Only $10146's event
 * pop so far, which is what clears the $4003B8 the cold boot's
 * drain gate reads; sis_10116 is the whole body and is the next
 * step. See board.c. */
void sis_board_vblank(void);

/* Run the cold-boot init once, as $117B2 does on the real ROM.
 *
 * Interrupts are masked on entry and $1464A unmasks them itself
 * partway through, so the frame waits after that point are live.
 * Call it once, from main, before the frame loop. */
void sis_board_boot(void);

/* $117B2's two halves, the cartridge's own top level. The frame does
 * its own waiting, so a caller must NOT pace around it the way
 * sis_board_pace does for sis_board_frame. See board.c. */
/* $1ACE0 as the BIOS's optional cartridge self-test hook, reached
 * from the $10054 jump slot. Answers 1 when the four banks total
 * $FB, which is what the BIOS's tst.l d0 at $3DFC wants. */
int sis_board_selftest(void);

void sis_board_top_boot(void);
void sis_board_top_frame(void);

/* What the cold boot staged but nothing performs yet: the record of
 * unported routines it reached. Exposed so a probe can read it back;
 * the sound latch beside it is sis_snd_latch in build/memmap.h. */
extern struct sis_pending sis_board_pending;

#endif /* SISYPHUS_BOARD_H */
