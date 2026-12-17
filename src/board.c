/* Sisyphus board wiring: the real cartridge addresses.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See board.h. Addresses here are the ones each header's "On the
 * board" note records, or were read straight off the disassembly
 * where no note existed - the $121A6 palette base and span from
 * $0121A6, and the $26B2A table and slice from $026B2A/$026B10.
 */
#include "board.h"

#include <stdint.h>

#include "frame.h"
#include "records.h"

/* THE FRAME PACER'S TWO CELLS ARE THE BOARD'S, NOT OURS. $28DEA,
 * which sis_frame_wait models, is five instructions:
 *
 *   clrb  0x400016        clear the tick
 *   tstb  0x400016        spin on it
 *   beq   back
 *   addqb #1,0x4003f0     bump the heartbeat
 *
 * so the tick is $400016 - the cell $10116 bumps every VBLANK - and
 * the counter is $4003F0, the HEARTBEAT. That matters beyond
 * faithfulness: $28788's deadman compares $4003F0 against $4003F2
 * and reboots the board through sis_deadman after 21 frames with no
 * change, so a frame pacer counting into a private byte leaves the
 * cell the deadman watches frozen at zero.
 *
 * This used to pass &tick_flag and &frame_count, main.c's own
 * bytes. They stay for main's loop and for the liveness tell
 * README describes; the cold boot uses the board's. */
#define B_TICK 0x400016u
#define B_HEART 0x4003F0u
/* The four stride-$60 foe slots, one of the six arm-record
 * bases and the table $1493C walks. */
#define B_FOES 0x401302u
/* The text descriptor $28624 blits each score through, which
 * the ROM hardcodes at $28F62, and the ROM x-column table its
 * counter indexes. */
#define B_TEXTDESC 0x40041Cu
#define B_SCOREX SIS_SCOREX_ADDR
/* The player slot stride, which $28624 walks the table by. */
#define B_SLOTSTRIDE 0xE2u

/* Our stand-in sound latch. Named in tools/memmap.py, which is where
 * its address lives now; the _ADDR spelling is what keeps the
 * contexts holding it const in ROM. */
#define B_SND_LATCH SIS_SND_LATCH_ADDR

extern volatile unsigned char tick_flag;
extern volatile unsigned char frame_count;

/* The image base. NULL with absolute offsets, so one "image"
 * covers every region the board has. */
#define SIS_MEM ((uint8_t *)0)

/* ---- the cells $1464A and the machines share ---- */

#define B_W0 0x400000u
#define B_W2 0x400002u
#define B_W6 0x400006u
#define B_W8 0x400008u
#define B_WA 0x40000Au
#define B_WE 0x40000Eu
#define B_SLOTS 0x400018u
#define B_MASTER 0x400390u
#define B_SETUP 0x400392u
#define B_F396 0x400396u
#define B_F39A 0x40039Au
#define B_F39C SIS_SCORE_REQUEST_ADDR
#define B_F39E 0x40039Eu
#define B_OPT_AE 0x4003AEu
#define B_F3A8 0x4003A8u
#define B_F3AA 0x4003AAu
#define B_F3AC 0x4003ACu
#define B_F3B2 0x4003B2u
#define B_F3B4 0x4003B4u
#define B_F3B6 0x4003B6u
#define B_F3B8 0x4003B8u
#define B_F3DC 0x4003DCu
#define B_F3DE 0x4003DEu
/* In the map now, because the substituted $18DCA reads it too. Six
 * users here under five names - .count, .build, .f3e2, .e2, .buildb -
 * so the macro is where the migration lands rather than the uses. */
#define B_F3E2 SIS_BOBJ_COUNT_ADDR
#define B_F3E4 0x4003E4u
#define B_F3E6 0x4003E6u
#define B_F3E8 0x4003E8u
#define B_F3EA 0x4003EAu
#define B_F3EE 0x4003EEu
#define B_F3F0 0x4003F0u
/* The display queue, one named run: the cursor long, the four bytes it
 * fills, and their last as the cap $26B66 clamps to. These were three
 * unrelated macros and the relationship was nowhere. */
#define B_F408 SIS_DISPQ_ADDR
#define B_F40C (SIS_DISPQ_ADDR + 4u)
#define B_F45C 0x40045Cu
#define B_F45E 0x40045Eu
#define B_F460 0x400460u
#define B_F768 0x400768u
#define B_TIMER 0x40075Au
#define B_MARB 0x4009A4u

/* $840000, cleared by the entry prologue; one more hardware cell
 * alongside the two mirrors below. */
#define B_LATCH 0x840000u
/* $400440, where the entry records the stack pointer. $10116 keeps
 * the lowest ever seen there; this write is the seed. */
#define B_SPMARK 0x400440u

/* The hardware the cold boot pokes. */
#define B_MIRROR0 0x800000u
#define B_MIRROR1 0x820000u
#define B_WDOG 0x880000u
#define B_PALETTE 0xB00000u
/* $12174 clears 2048 longs from here: the whole playfield, which is
 * the same base board_13ee6 blits its decoded rows into. */
#define B_PLAY 0xA00000u
#define B_VIDEO 0xA03000u
#define B_VIDEND 0xA03F00u

/* BIOS-owned work RAM, from bios.h's notes. */
#define B_BIOS_CTL 0x401FFCu
#define B_BIOS_REC 0x401F7Au
#define B_BIOS_TAB 0x401F04u
#define B_BIOS_FLAGS 0x401F1Cu
#define B_BIOS_DEST 0x401F14u
#define B_BIOS_ATTR 0x401F20u
#define B_BIOS_ZERO 0x401F28u
#define B_BIOS_LIVE 0x401F30u
#define B_BIOS_MODE 0x401F42u
#define B_BIOS_LIMIT 0x401F00u
#define B_BIOS_SLICE 0x401F44u

/* BIOS ROM tables. */
#define B_SHTAB 0x72A5u
#define B_ADV 0x72A0u
#define B_CTRTAB 0x795Au

/* Cartridge ROM. */
#define B_CFG 0x10072u
#define B_SIG 0x10000u
#define B_CTRCFG 0x1006Fu
/* B_LVL_SLICE and B_LVL_TAB were $1FC10 and $20534 here. The map names
 * them SIS_LVLSLICE_ADDR and SIS_LVLTAB_ADDR now, and sis_lvltable
 * reads them there, which is where $26B2A has them as immediates. */
#define B_TAIL_SRC 0x1FBD0u
#define B_DESC0 0x22A1Au
#define B_DESC1 0x228E2u

/* ---- cells only the master machine reads ---- */

/* Every one of these is the address struct sis_1101e's own field
 * comment gives. */
#define B_F3A4 0x4003A4u   /* picks state 2's audit index */
#define B_T54 0x400654u
#define B_T56 0x400656u
#define B_T58 0x400658u
#define B_SEED 0x1F1C8u       /* the ROM byte state 5 sign-extends */
#define B_LEAD0 0x22A26u      /* $11654's two leading descriptors */
#define B_LEAD1 0x22A32u
#define B_FA0 0x22A7Au        /* and flavour A's three */
#define B_FA1 0x22A86u
#define B_FA2 0x22A92u
#define B_MDEREG0 0x22A56u    /* flavour B's three, which arm 1 also
                               * hands to bios_dereg */
#define B_MDEREG1 0x22A62u
#define B_MDEREG2 0x22A6Eu

/* ---- the VBLANK body's cells, $10116 and $28788 ---- */

/* Read off $28788's and $10116's disassembly and cross-checked
 * against the addresses tests/phosphor/diff_28788.rhai and its
 * siblings stage on the real board. */
#define B_ACK 0x8A0000u        /* the video latch $10116 clears */
#define B_C14 0x400014u        /* the second byte counter it bumps */
#define B_FRAMES 0x400010u
#define B_FLIP 0x4003B0u       /* the option word with bit 3 flipped */
#define B_REG_OPT 0x860000u
#define B_SEEN 0x4003F2u       /* the deadman's remembered heartbeat */
#define B_DEAD 0x4003F4u       /* and its counter */
#define B_SCR_DIR 0x400004u
#define B_SCR_PAGE 0xA02000u
#define B_SCR_LIST 0xA02180u
#define B_ANIMA_LO 0x20B34u    /* $26BEE's table pair and cells */
#define B_ANIMA_HI 0x20B54u
#define B_ANIMA_OUT_LO 0xB00006u
#define B_ANIMA_OUT_HI 0xB0000Eu
#define B_ANIMB_LO 0x20B74u    /* $26C78's */
#define B_ANIMB_HI 0x20B94u
#define B_ANIMB_OUT_LO 0xB00016u
#define B_ANIMB_OUT_HI 0xB0001Eu
#define B_QCAP (SIS_DISPQ_ADDR + 7u)  /* $26B66's cursor cap */
/* $26B88's record and destination tables. In the map now, because the
 * substituted $26B88 reads them at Atari's address and a second
 * spelling here is what lets the two drift. */
#define B_RECTAB SIS_RECTAB_ADDR
#define B_DSTTAB SIS_DSTTAB_ADDR
#define B_BALLPORT 0xF20000u
#define B_INPORT 0xF60001u
#define B_BOBJ SIS_CELLS_ADDR
#define B_BIOS_CRED 0x401FF7u
#define B_BIOS_SPARE 0x401FF5u
#define B_BIOS_TICKS 0x401FF8u
#define B_BIOS_STAMP 0x401F82u
#define B_BIOS_ACCT 0x401F81u

/* ---- the records the port writes through ---- */

/* These are the only pieces that need work RAM, and sys1.ld puts
 * them above the record block. Nothing drains them yet: the staged
 * blits are never blitted, the sound latch is never handed to the
 * sound driver, and the pending record only says which unported
 * routines were reached. The latch itself is no longer a variable
 * here - it is a named cell in tools/memmap.py, reserved by the
 * generated map rather than by a section of its own. */
struct sis_pending sis_board_pending;
static struct bios_blit board_blit;
static struct bios_vmode board_vmode;

/* STILL MUTABLE, and the only one of the three that has to be:
 * $11452 and its siblings write `level` through this context
 * before each call, so the struct is an argument as well as a
 * table. It keeps its boot fill below. */
/* board_lvl was here: the last wiring context that had to be MUTABLE,
 * because callers set its `level` field before each call. sis_lvltable
 * takes the level as an argument now and reads both tables from the
 * map, so the context is gone. */

/* The other two used to sit beside it in .bss for no reason at
 * all: their routines took non-const pointers although neither
 * writes a field, and every value here is a compile-time
 * constant. With the signatures corrected they are ROM
 * initializers like the rest.
 *
 * That is the linker script's own prescription for .bss growing
 * into the stack's headroom, and it is what made room for the
 * witnesses the wired arms need. */
/* $13068's closure: its own eight cells plus the two tables it
 * shares with the script interpreter. See board.h. */
static const struct sis_13068 board_drive = BOARD_DRIVE(SIS_MEM);

static const struct sis_armreset board_arms = {
    .mem = SIS_MEM,
    /* The six arm-record arrays, contiguous and in the order
     * $10392 walks them. */
    .f0ba = 0x4019F8u,
    .f096 = 0x401890u,
    .f07a = 0x401482u,
    .f006 = B_FOES,
    .effe = 0x4009A4u,
    .f016 = SIS_CELLS_ADDR
};

/* board_pal was here: an image, B_PALETTE and a count of 512. All
 * three are sis_palette in the generated map now, and sis_palclear
 * takes nothing - the same shape the ROM's $121A6 has. */

/* ---- the const contexts, all of which land in ROM ---- */

static const struct bios_reg board_reg = {
    B_BIOS_TAB, B_BIOS_FLAGS, B_BIOS_DEST,
    B_BIOS_ATTR, B_BIOS_ZERO, B_BIOS_LIVE
};

static const struct bios_dereg board_dereg = {
    B_BIOS_TAB, B_BIOS_FLAGS,
    {{B_VIDEO, B_BIOS_MODE, B_SHTAB}, B_ADV, B_BIOS_LIMIT}
};

static const struct bios_counter board_ctr = {
    B_BIOS_CTL, B_CTRTAB, B_CTRCFG
};

static const struct sis_boot board_boot = {
    B_OPT_AE, B_F3B2, B_F3B4, B_F3B6, B_F3B8, {B_BIOS_SLICE}
};

/* $28580's four descriptor cells and the string buffers they are
 * pointed at, from machine.h's note. */
static const struct sis_28580 board_desc = {
    {B_CFG, B_SIG, B_BIOS_MODE,
     {B_BIOS_LIMIT, 0x401F3Au, 0x401F02u, 0x401F3Cu, 0x401F3Eu},
     B_BIOS_TAB, B_BIOS_FLAGS, B_VIDEO, B_VIDEND},
    {0x400412u, 0x40041Eu, 0x40042Au, 0x400436u},
    {0x4006ACu, 0x4006D0u, 0x4006E2u, 0x4006F4u}
};

static const struct sis_1464a board_cold = {
    SIS_MEM,
    B_W0, B_W2, B_W6, B_W8, B_WA, B_WE,
    B_MIRROR0, B_MIRROR1, B_WDOG,
    B_SLOTS, B_MARB, B_MASTER,
    B_F396, B_F39C, B_F39E, B_F3A8, B_F3AA, B_F3AC,
    B_F3B2, B_F3B4, B_F3B8,
    B_F3DC, B_F3DE, B_F3E2, B_F3E6, B_F3EA, B_F3EE, B_F3F0,
    B_F408, B_F40C,
    B_F45C, B_F45E, B_F460,
    B_DESC0, B_DESC1,
    B_F3B8,                      /* sis_sound's suppression word */
    B_SND_LATCH,                 /* snd_latch, pinned by sys1.ld */
    B_BIOS_CTL, B_BIOS_REC,
    &sis_board_pending, &board_blit, &board_vmode,
    &board_reg, &board_dereg, &board_ctr,
    /* board_lvl was the entry before board_arms, matching the `lvl`
     * field removed from struct sis_1464a. A POSITIONAL list and a
     * struct have to be kept in step by hand: drop one without the
     * other and every field after it shifts silently. */
    &board_arms,
    &board_desc, &board_boot,
    (volatile uint8_t *)B_TICK, (volatile uint8_t *)B_HEART
};

/* ---- the VBLANK body, $10116 into $28788 ---- */

/* WHAT IS WIRED AND WHAT THE COLD BOOT GATES OFF.
 *
 * $28788 runs its whole chain every frame, so every context it
 * dereferences unconditionally is filled in below. Four are left
 * null on purpose, each behind a gate the cold boot itself closes -
 * the same staging tests/phosphor/diff_28788.rhai uses to keep them
 * out of its own run:
 *
 *   the display build (bt, xt, pg, list, count)
 *       gated by $4003E2, which $1464A clears. A clear build byte
 *       skips both the option republish and $26F3E.
 *   pclock's slot-word formatter (sword)
 *       $28A96 returns before reaching it while $4003A2 holds $FF,
 *       which $1464A stamps at $0146DC as 4(A3).
 *   svc's scroll seam (seam)
 *       $28972 touches it only while SERVICE is held down.
 *
 * The scroll is wired even though $400008 keeps it off during the
 * cold boot, because its addresses were all confirmed and leaving
 * it null would be a landmine the first time that byte is set.
 *
 * DO NOT add a caller that opens one of those gates without filling
 * the context first. A null here is an address of zero, and address
 * zero is BIOS ROM.
 *
 * Designated initialisers, against the positional style the rest of
 * this file uses, because struct sis_vblank has forty-two members
 * and a misaligned positional field would be a silent wrong
 * address - which is the failure board.h's header warns about. The
 * fields NOT named are exactly the gated ones above. */

static const struct sis_scroll board_scroll = {
    .speed = B_WA, .dir = B_SCR_DIR, .acc = B_W2, .reg = B_MIRROR1,
    .opt = B_OPT_AE, .page = B_SCR_PAGE, .list = B_SCR_LIST
};

static const struct sis_anim board_anim_a = {
    .rec = B_SLOTS, .nplay = B_F396,
    .tab_lo = B_ANIMA_LO, .tab_hi = B_ANIMA_HI,
    .out_lo = B_ANIMA_OUT_LO, .out_hi = B_ANIMA_OUT_HI
};

static const struct sis_anim board_anim_b = {
    .rec = B_SLOTS, .nplay = B_F396,
    .tab_lo = B_ANIMB_LO, .tab_hi = B_ANIMB_HI,
    .out_lo = B_ANIMB_OUT_LO, .out_hi = B_ANIMB_OUT_HI
};

static const struct sis_tick board_vtick = {
    .inner = B_F460, .outer = B_F45E, .qc = B_F408, .cap = B_QCAP
};

/* board_patch stood here with {B_F408, B_F40C, B_RECTAB, B_DSTTAB} -
 * the same four cells rom3.c named. sis_26b88 reads them out of the
 * map now and takes nothing, so the wiring is gone. */

/* sword stays null: $4003A2 holds $FF through the cold boot. */
static const struct sis_pclock board_pclock = {
    .rec = B_SLOTS, .nplay = B_F396, .statew = B_MASTER,
    .aux = B_F39E,
    .out_lo = B_ANIMB_OUT_LO, .out_hi = B_ANIMB_OUT_HI
};

static const struct sis_ball board_ball = {
    .rec = B_SLOTS, .port = B_BALLPORT
};

static const struct bios_state board_bios = {
    B_BIOS_CTL, B_BIOS_CRED, B_BIOS_SPARE,
    B_BIOS_TICKS, B_BIOS_STAMP, B_BIOS_ACCT
};

/* seam stays null: only reached while SERVICE is held. */
static const struct sis_svc board_svc = {
    .in = {B_INPORT, B_F3A8, B_F3AA, B_F3AC},
    .statew = B_MASTER, .nplay = B_F396, .rec = B_SLOTS,
    .flagb = B_F3B2, .watchdog = B_WDOG,
    .bios = &board_bios
};

/* board_bobj stood here with {B_BOBJ, B_F3E2} - SIS_CELLS_ADDR and
 * SIS_BOBJ_COUNT_ADDR, the two rom3.c named. sis_18dca reads them out
 * of the map now and takes nothing. */

static const struct sis_sndpick board_sndpick = {
    SIS_SND_TIMER_ADDR, B_F3B8, B_SND_LATCH
};

static const struct sis_vblank board_vbl = {
    .latch = B_F39A, .frames = B_FRAMES,
    .vscroll = B_W0, .hscroll = B_W2,
    .opt = B_OPT_AE, .flip = B_FLIP,
    .reg_h = B_MIRROR1, .reg_v = B_MIRROR0, .reg_opt = B_REG_OPT,
    .watchdog = B_WDOG,
    .sndw = B_F3EA, .sndflag = B_F3EE,
    .heart = B_HEART, .seen = B_SEEN, .dead = B_DEAD,
    .build = B_F3E2,
    .statew = B_MASTER, .w392 = B_SETUP, .w75a = B_TIMER,
    .scr_arm = B_W8, .scr_dir = B_WA, .scr_tick = B_C14,
    .snd_dis = B_F3B8, .snd_latch = B_SND_LATCH,
    .scroll = &board_scroll,
    .anim_a = &board_anim_a, .anim_b = &board_anim_b,
    .tick = &board_vtick,
    .pclock = &board_pclock, .ball = &board_ball,
    .svc = &board_svc, .boot = &board_boot,
    .sndpick = &board_sndpick, .bios = &board_bios,
    .vstage = &board_blit
};

static const struct sis_vbl_entry board_vbl_entry = {
    .ack = B_ACK, .c16 = B_TICK, .c14 = B_C14, .spmark = B_SPMARK,
    .v = &board_vbl
};

/* ---- the cartridge entry prologue, $100A8 ---- */

/* The six things the real cartridge's entry does before it reaches
 * $117B2 and the cold boot, read off the staged image at $100A8:
 *
 *   moveb #-1,0x40000e      the byte $1464A branches three ways on
 *   movel %sp,0x400440      the stack mark
 *   clrw  0x840000
 *   movew #-1,0x4003b6
 *   movew #128,0x4003ae     the option word
 *   jsr   0x100e0
 *
 * WHY THIS MATTERS, and it is not cosmetic: $40000E decides whether
 * $1464A runs its state-0 block, and that block ends in a wait for
 * $4003AC's low bits or $40039E reaching -1 - neither of which
 * anything in the loop moves. The real board skips the block
 * entirely, because $40000E is negative. The BIOS leaves work RAM
 * zeroed and we wrote nothing, so we took the full path and parked
 * there forever: main's frame loop had never run a single iteration.
 * See project-sisyphus-main-loop-never-runs-qwjx.
 *
 * $100A8 is the entry itself, the target of jump-table slot 0, not
 * an inventoried routine - $10062 to $100A7 is config bytes and the
 * checksum directory. Its counterpart here is crt0, which calls
 * this before main. The ROM has a second door at $100D8 that sets
 * $40000E from d0 and rejoins below the -1 store; that is the
 * re-entry path, and it is what makes the three-way branch
 * meaningful. We have no re-entry yet, so only the cold door
 * exists here.
 *
 * The stack pointer arrives as an argument because C cannot read
 * it and crt0 can, which keeps every ADDRESS in this file. */

/* Both defined below, next to the contexts they need; declared here
 * because the entry arms the staged accesses before anything can
 * reach one. */
extern struct sis_accessreq sis_board_access;
static void board_access_perform(uint32_t entry, uint16_t arg);

void sis_board_entry(uint32_t sp)
{
    /* Written through direct volatile casts rather than the membus
     * accessors, for two reasons. It is what main.c already does
     * for the watchdog, and on this target each of these IS the
     * single instruction the ROM uses - a uint16_t store is a
     * move.w and a uint32_t store a move.l, both big-endian by the
     * CPU. Going through the accessors would also index a NULL
     * base inside this translation unit, where cppcheck can see
     * the literal and is right to object; the rest of the file
     * only ever PASSES that base to another unit. */
    *(volatile uint8_t *)B_WE = 0xFF;
    *(volatile uint32_t *)B_SPMARK = sp;
    *(volatile uint16_t *)B_LATCH = 0;
    *(volatile uint16_t *)B_F3B6 = 0xFFFF;
    *(volatile uint16_t *)B_OPT_AE = 0x80;
    /* Arm the staged accesses to actually happen. Here and not in an
     * initialiser because the record lives in .bss - see its comment
     * - and here rather than later because $100E0 below is already
     * past the point where a staged access could be reached. */
    sis_board_access.perform = board_access_perform;
    sis_100e0(SIS_MEM, &board_boot, &board_vmode);
}

/* The VBLANK body, and only a piece of it yet.
 *
 * $100E0 above arms $4003B8 at 300, and $1464A's gate at $014810
 * runs the second drain for any non-zero value there - a drain whose
 * own countdown re-arms the cell through $100E0 and so cannot end
 * it. The real board never enters it: $1464A spends 60 frames in
 * $28DB8 first, and during those frames the VBLANK chain clears the
 * cell, so the gate sees zero. Measured on the board - the cell is
 * 300 at $1464A entry, and the single write that zeroes it comes
 * from $10162, inside $10146, 60 frames later.
 *
 * $10146 is the only part of that chain this needs, so it is the
 * only part wired. It has to run from the INTERRUPT, not from
 * main's loop: during those 60 frames main is parked inside
 * sis_delay, so a call from the loop would never happen.
 *
 * THE WHOLE BODY IS ALREADY PORTED and belongs here: sis_10116 is
 * the real VBLANK slot - acknowledge, two byte counters, $28788,
 * and the $400440 stack mark - with vblank.h noting that the
 * register save and the rte belong to crt0, which is exactly the
 * shape below. Wiring it needs struct sis_vbl_entry's context, 19
 * structs and about 140 fields, and then this becomes a call to
 * sis_10116 and the seed write above becomes the mark it keeps. */
/* ---- the master state machine, $1101E, once per frame ---- */

/* WHICH MASTER STATES ARE DISPATCHABLE, and why there is a gate.
 *
 * sis_1101e has seven arms and between them they reach a context
 * closure of 75 structs - about 800 address fields - because states
 * 3 and 5 call $10504, whose round-prep chain descends through the
 * terrain builder into the physics and respawn leaves. Most of that
 * is not wired.
 *
 * These are the arms whose ENTIRE reachable context is filled in:
 *
 *   0  pends $10FCE and nothing else; needs only the record
 *   4  two cell writes, a frame wait, and records $16A20
 *   6  the re-entry clear: three cell writes, the playfield clear,
 *      the level table, a sound, a $B4 delay, and the handoff to
 *      state 2. Needed one field, `play`.
 *
 * ARM 6 IS UNREACHABLE FROM WHERE THIS BOARD SITS. The master word
 * is 0, arm 0 never changes it, and only arm 6 itself writes a 2.
 * It is wired because its contexts are complete, and it is proved by
 * tests/phosphor/arm6.rhai PLANTING the master word rather than
 * waiting for a transition that cannot come - the same technique the
 * slot wirings used. Wiring an arm no test can reach would be the
 * thing this comment warns against.
 *
 * Any other state is tallied in sis_board_unwired and skipped, so
 * an arm we cannot serve is visibly declined rather than a NULL
 * dereference. tests/test_machine.c does the same thing with
 * mctx.prep = 0 and a staged master word; here the board picks the
 * state, so the gate has to be explicit.
 *
 * TO WIDEN IT: wire the contexts an arm reaches, add its bit, and
 * extend ourboot.rhai to assert what the arm does. Never add a bit
 * without the contexts - an absent field is an address of zero, and
 * address zero is BIOS ROM.
 *
 * What each remaining arm still needs, over what is already here:
 *
 *   1  setupm ($11452) and loader ($11654) - and $11452 calls
 *      $10504 whenever the master word is 1, which the board does
 *      at frame 371, so arm 1 pulls in the whole prep chain
 *   2  audit (a staging record) and clear ($11428); lvl, bios and
 *      sndpick are already below
 *   3  vclear, text, olist, and prep
 *   5  clear, reset, level, build, and prep
 *
 * The master word our cold boot leaves is 0, so arm 0 is what
 * actually runs today. $117B2 sets it to 1 after $1464A returns,
 * which is the step that makes arm 1 - attract - the live one.
 */
#define SIS_BOARD_STATES ((1u << 0) | (1u << 4) | (1u << 6))

volatile uint16_t sis_board_state;
volatile uint16_t sis_board_unwired;
volatile uint32_t sis_board_unwired_n;

/* Designated initialisers, against the positional style the rest of
 * this file uses, and deliberately: struct sis_1101e has fifty
 * members and the fields NOT named here are exactly the unwired
 * contexts above. A misaligned positional field would be a silent
 * wrong address, which is the failure board.h's header warns about.
 *
 * In ROM, like every other context here. */
/* $11654, the loader both machines end in. Every address is in
 * machine.h's note; its whole closure was already built, so this is
 * the cheap half of arm 1. The other half is $11452, whose own
 * closure is 72 contexts and about 740 fields because it calls
 * $10504 whenever the master word is 1 - which is what attract
 * actually costs. */
static const struct sis_11654 board_loader = {
    SIS_MEM,
    B_SETUP, B_F3EA, B_F3EE, B_MASTER,
    B_LEAD0, B_LEAD1,
    {B_FA0, B_FA1, B_FA2},
    {B_MDEREG0, B_MDEREG1, B_MDEREG2},
    &board_blit, &board_reg,
    (volatile uint8_t *)B_TICK, (volatile uint8_t *)B_HEART
};

/* Arm 0's body: $10FCE, the per-frame driver, which the board
 * now CALLS rather than records. Six of its eleven callees are
 * unported and record themselves. Of the five that are ported,
 * only the ones named here have their addresses; the rest stay
 * null and record their entry address instead, so each is
 * visibly declined until its closure is built rather than being
 * a wrong address nobody notices. */
/* $28624, the score uploader: every address is in the ROM's own
 * instructions rather than inferred. $400018 and $E2 are the
 * player table and its stride, $400396 the count word the
 * counter is compared against, $40039C the request byte,
 * $23D3A the x-column table, and $40041C the descriptor the
 * blit is staged through. */
static const struct sis_scoreup board_scoreup = {
    .slots = B_SLOTS,
    .stride = SIS_PLAYER_STRIDE,
    .count = B_F396,
    .flag = B_F39C,
    .xtab = B_SCOREX,
    .desc = B_TEXTDESC,
    .stage = &board_blit
};

/* The three display cells every packer in the frame publishes
 * its point through: $400690 and $400692 take the slot's x and
 * y, $40097E is the scroll reference the pack subtracts. Named
 * once here because four contexts below want the same three. */
#define B_G690 (SIS_DISPBLOCK_ADDR + 0x26u)
#define B_G692 (SIS_DISPBLOCK_ADDR + 0x28u)
#define B_H97E 0x40097Eu
/* The seven stride-$42 acid records: the same table $10392's
 * arm reset knows as f07a. */
#define B_ACIDS 0x401482u

/* $189E2's text walk. The gate is INVERTED from $1912C's, which
 * reads the same $400394 word: this one runs only while that
 * word is zero, so it is live in attract and dead in a round. */
static const struct sis_189e2 board_textwalk = {
    .mem = SIS_MEM,
    .gate = SIS_LEVEL_ADDR,
    .recs = 0x40098Cu,
    .count = B_F396
    /* `.pos` is gone: sis_textpos reads $400690, $400692 and $40097E
     * out of the map, which is where $18A1E has them as literals. The
     * B_G690/B_G692/B_H97E macros stay - board_isopack and
     * board_recwalk's `.pub` triple still take them. */
};

/* $17230's acid walk, over the seven stride-$42 records at
 * $401482 - the same table $10392's arm reset knows as f07a.
 *
 * `move.slot` is left zero on purpose: the ROM hands the record
 * itself to the mover, so sis_1725a fills that field per call.
 * The mover's own base and count are the PLAYER table and its
 * count, not the acids': $1D242 scans the players to decide
 * which one a acid chases. */
static const struct sis_1725a board_acid = {
    .mem = SIS_MEM,
    .move = {SIS_MEM, 0, B_SLOTS, B_F396},
    .pack = {B_G690, B_G692, B_H97E}
};

/* The shared enemy-movement tables, wanted by every mover the
 * frame reaches. `base` and `cnt` are the PLAYER table and its
 * count - what an enemy chases - while `rec` is the enemy record
 * table itself. The three ROM tables are the collision bitmap at
 * $24496, which $19460 indexes by cell row and tests by column
 * bit, and the two step tables $19976 walks. */
/* TYPES 7, 8 AND 9's nine records on a $28 stride, which were
 * B_FOERECS - a second thing called "foe" when the Marble Munchers
 * are TYPE 4 at $401302 and this array is not them. The three types
 * share one set of record pointers at $1F096, so the name says the
 * types rather than guessing what they hold; dchain.h's "seed
 * records" is $18FFA's framing of the same bytes.
 *
 * IT STAYS A LITERAL, and that was measured rather than assumed.
 * Spelling it SIS_CELLS_ADDR + $DF4 reads better - $401890 does lie
 * inside that $11AC region, the way type 4 sits at +$866 - but
 * wirecheck took 446 proven literals to 444 and raised NOTHING: it
 * cannot evaluate the sum, so both fields left the count without
 * becoming review items. Only an exact literal clears a field, so
 * a prettier spelling that costs two verified addresses is a bad
 * trade. The name was the problem; the literal never was.
 *
 * The chain is worth recording even unspelled, since every step is
 * a stride times a count: from sis_cells at $400A9C, 25 x $56
 * drive records reach $401302, 4 x $60 reach $401482, 7 x $42
 * reach $401650, 36 x $10 wave records reach $401890 - and 9 x $28
 * from here lands on $4019F8, type $0F's base. */
#define B_T789RECS 0x401890u
#define B_RNG 0x4003A6u

static const struct sis_foe board_foe = {
    .mem = SIS_MEM,
    .rng = B_RNG,
    .base = B_SLOTS,
    .cnt = B_F396,
    .rec = B_T789RECS,
    .t0 = 0x24496u,
    .t1 = 0x244B6u,
    .t2 = 0x244D6u
};

/* $1912C's record walk, gated on $400394 holding 4 - the inverse
 * of the text walk above, so the two are never both live. */
static const struct sis_1912c board_recwalk = {
    .mem = SIS_MEM,
    .gate = SIS_LEVEL_ADDR,
    .play = B_SLOTS,
    .count = B_F396,
    .recs = B_T789RECS,
    .foe = &board_foe,
    .pub = {B_G690, B_G692, B_H97E}
};

/* The spawn-record tables. The queue is the same $4003BC the
 * display list sorts and $18F46 unqueues from, so a spawn that
 * is torn down gives its entry back to that one queue. */
#define B_QUEUE SIS_DLIST_ADDR
#define B_QEND 0x4003DBu
#define B_BTAB SIS_IDMAP_ADDR

static const struct sis_spawn board_spawn = {
    /* The record-box tables $1B12A picks between on the record's
     * TYPE byte: types 1, 2, 4, $E, 7-9, $F, then everything
     * else, and last the three RAM ones. $401654 and $401656 are
     * the same $401650 wave table the driver below walks, read at
     * +4 and +6 of its $10 stride, and $40098C is the text record
     * table the text walk above uses - one table, three readers. */
    .ext = {.eff6 = SIS_EXTAB_T1_ADDR, .effe = SIS_EXTAB_T2_ADDR,
            .f006 = SIS_EXTAB_T4_ADDR, .f07a = SIS_EXTAB_T0E_ADDR,
            .f096 = SIS_EXTAB_T789_ADDR, .f0ba = SIS_EXTAB_T0F_ADDR,
            .f016 = SIS_DRIVETAB_ADDR,
            .w1658 = SIS_CELLS_ADDR + 0xBB8u,
            .w098c = SIS_HUDREC_ADDR},
    .q = B_QUEUE,
    .qend = B_QEND,
    .spawn = 0x4001DCu,
    .send = 0x40038Eu,
    .btab = B_BTAB
};

static const struct sis_18972 board_isopack = {B_G690, B_G692, B_H97E};

/* $1844A's wave driver, gated on $400394 holding 3. The 36
 * stride-$10 records at $401650 are the same ones the hitbox
 * tables above read at +4 and +6. */
static const struct sis_1844a board_wave = {
    .mem = SIS_MEM,
    .gate = SIS_LEVEL_ADDR,
    .arm = 0x400760u,
    .recs = 0x401650u,
    .idtab = 0x242F6u,
    .ptr764 = 0x400764u,
    .seq0 = 0x21342u,
    .snd_lo = 0x1EFB6u,
    .snd_hi = 0x1EFD6u,
    .sdis = B_F3B8,
    .slatch = B_SND_LATCH,
    .q = B_QUEUE,
    .t1 = B_BTAB,
    /* An integer-to-pointer cast, not a cast off SIS_MEM: going
     * through the byte base would widen a uint8_t* to a uint16_t*
     * and trip -Wcast-align. Same idiom as the latch writes. */
    .rng = (uint16_t *)B_RNG,
    .spawn = &board_spawn,
    .pack = &board_isopack
};

/* $12FD0's setup helper, wired as far as its addresses are
 * confirmed. The plant and the word copy are read straight off
 * $12FD0, $12D46 and $11AC2: the record pointer table at $1F016,
 * the script the plant stores at +0x3A, the $400974 request
 * pair, and a $42-word copy from $1D370 to $40076E - the same
 * redirect table the ground probe reads.
 *
 * `drive` IS WIRED NOW, and the note that said otherwise was
 * stale by the time anyone read it twice. It claimed "the
 * publish-request and script tables are not transcribed yet";
 * both were, elsewhere - rom3.c has carried a complete
 * sis_pubreq since $13334, and boardrespawn.c a complete
 * sis_script with every field cited. What was genuinely missing
 * was only $13068's OWN EIGHT CELLS, and those are read off its
 * entry in BOARD_DRIVE.
 *
 * SO THE SHARED PARTS ARE MACROS, the way BOARD_EMIT and
 * BOARD_SPAWN_BOX already were: BOARD_PUBREQ and BOARD_SCRIPT in
 * board.h, used here and in boardrespawn.c rather than spelled
 * twice. The declines stay in the signature because a board may
 * still want to opt out; this one no longer does.
 *
 * It is const and lives in ROM like the rest. $12FD0 and its two
 * leaves used to take non-const contexts although none of the
 * three ever writes one, and a mutable initialized global has
 * nowhere to go here: .data has no region, and filling it at
 * boot instead cost more than .text_a had left. The three
 * signatures now say const, which is what they always meant. */
struct sis_13068_decline sis_board_drive_declined;

/* The $19BAA closure lives in board_rsp.c: it is near a kilobyte
 * and .text_a has ~174 bytes free, while board_rsp.c falls into
 * .text_c through the catch-all. */
extern const struct sis_19baa board_19baa;
extern const struct sis_158cc board_158cc;
extern const struct sis_foetick board_foetick;
extern const struct sis_251de board_251de;
extern const struct sis_13ee6 board_13ee6;

static const struct sis_12fd0 board_helper = {
    .mem = SIS_MEM,
    .state_addr = SIS_LEVEL_ADDR,
    .slot_base = B_SLOTS,
    .count_addr = B_F396,
    .f75e_addr = 0x40075Eu,
    .f75c_addr = 0x40075Cu,
    .base9c = SIS_CELLS_ADDR,
    /* The four recctl cells used to follow here - $400974, $40075C,
     * B_QUEUE and B_BTAB, the first two as literals. sis_recctl reads
     * all four out of the map now. */
    .plant = {SIS_MEM, 0x1D854u, 0x1F016u},
    /* $11AC2's dbf runs its $41 immediate one past, so $42. */
    .copy = {SIS_MEM, 0x40076Eu, 0x1D370u, 0x42u},
    .drive = &board_drive,
    .declined = &sis_board_drive_declined
};

static const struct sis_10fce board_frame = {
    .mem = SIS_MEM,
    .heart = B_HEART,
    .pend = &sis_board_pending,
    .text = &board_textwalk,
    .marb = &board_158cc, /* $158CC, wired; its shell is declined */
    .pub = &board_19baa, /* $19BAA, wired: flag word stays 1 */

    .helper = &board_helper,
    .score = &board_scoreup,
    .foes = B_FOES,
    .foe = &board_foetick, /* $1493C, wired; its fold is declined */
    .sup = &board_251de,   /* $251DE, wired; its respawn is declined */
    /* $13EE6, wired; its decode and transition are both declined
     * and its ramp reads the data hole. See board_rsp.c. */
    .scroll = &board_13ee6,
    .acids = B_ACIDS,
    .acid = &board_acid,
    .recs = &board_recwalk,
    .wave = &board_wave
};

/* Defined below, with $11452's own section: board_master needs it and
 * so does board_117b2, and it has to sit after the sub-contexts IT
 * references. */
extern const struct sis_11452 board_setupm;

static const struct sis_1101e board_master = {
    .mem = SIS_MEM,
    /* One field for the $400390 run: B_SETUP, SIS_LEVEL_ADDR, B_F396,
     * B_F39A, B_F3A4 and B_F3AC are +2, +4, +6, +$A, +$14 and +$1C
     * off it, and the code reaches them by displacement. */
    .master = B_MASTER, .timer = B_TIMER,
    .slots = B_SLOTS,
    /* The $4003E2 run is still a field; $400006 is not wired at all,
     * because sys1.ld names it and the code reaches it as
     * sis_ram_006. See machine.h for why the two differ. */
    .f3e2 = B_F3E2,
    .f460 = B_F460,
    .f768 = B_F768,
    /* Arm 6's playfield clear. The only field that arm needed: its
     * level table, sound, delay and cell writes were all here. */
    .play = B_PLAY,
    .t54 = B_T54, .t56 = B_T56, .t58 = B_T58,
    .seed = B_SEED,
    .dereg = {B_MDEREG0, B_MDEREG1, B_MDEREG2},
    .snd_dis = B_F3B8, .snd_latch = B_SND_LATCH,
    .pend = &sis_board_pending,
    .dreg = &board_dereg,
    .bios = &board_bios,
    .desc = &board_desc,
    .sndpick = &board_sndpick,
    .loader = &board_loader,
    /* Arm 1's own setup pass, the same context $117B2's prologue
     * runs. Two fields, one object: sis_117b2 calls it `setup` and
     * sis_1101e calls it `setupm`, and leaving the second null was
     * why $11452 kept reaching the pending record after the first
     * was wired. */
    .setupm = &board_setupm,
    .frame = &board_frame,
    .tick = (volatile uint8_t *)B_TICK,
    .counter = (volatile uint8_t *)B_HEART
};

/* ---- $16EC6, the level builder ---- */

/* ONE bank staging record for all three contexts below, because the
 * board has one bank register. $16EC6, $1A444 and $1AD54 each stage
 * through $2FFB8 and $2FF28, and sis_stage_access only witnesses the
 * call, so three separate records would be three views of one piece
 * of hardware - and .bss has 20 bytes free, not 36. */
/* The three routines the staged entries name, and their contexts.
 * All const, so they land in ROM and cost no work RAM. Addresses are
 * the ones machine.h's own field comments give. */
static const struct sis_accesscopy board_accesscopy = {
    .mem = SIS_MEM,
    .src = 0x087A28u,
    .dst = 0x087A48u
};

static const struct sis_accessword board_accessword = {
    .mem = SIS_MEM,
    .window = 0x080000u,
    .table = 0x080080u
};

static const struct sis_2bc5c board_accessmulti = {
    .mem = SIS_MEM,
    .window = 0x080000u,
    .alt = 0x086984u,
    .table = 0x080080u,
    .copy = &board_accesscopy
};

/* Perform the access sis_stage_access just recorded. The entry says
 * which routine the ROM reaches at that point, and these are our
 * ports of exactly those three - so this is a dispatch, not a model.
 *
 * $2FF28 is the one that matters most to get right: it STORES, where
 * the other two only read, so declining it left a write the ROM makes
 * and we did not. */
static void board_access_perform(uint32_t entry, uint16_t arg)
{
    switch (entry) {
    case SIS_ACCESS_IDX:
        (void)sis_2ffb8(&board_accessword, (int16_t)arg);
        break;
    case SIS_ACCESS_FIXED:
        sis_2ff28(&board_accesscopy);
        break;
    case SIS_ACCESS_SEQ:
        (void)sis_2bc5c(&board_accessmulti, (int16_t)arg);
        break;
    default:
        break;
    }
}

/* .bss, and the hook assigned by sis_board_entry rather than written
 * here: an initialiser would move this into .data, which sys1.ld
 * gives no region precisely so a mutable initialised global cannot
 * appear. */
struct sis_accessreq sis_board_access;

/* $16EC6's level set. Every field cited to the instruction in $16EC6
 * that names it, not to the field's own name.
 *
 * THE LEVEL RECORD IS IN ROM AND THIS ROUTINE LOOKS IT UP. `rectab`
 * is $2BE00 and the record for level 0 is $2BEE2, pointers and all;
 * two harvest fixtures died trying to invent one before that was
 * clear. See docs/ab-ram.md. */
/* The relocated level blob, placed by sys1.ld wherever it fits - at
 * $155F0 in the current link. Declared here for the `rectab` note
 * below even though nothing can reference it yet; the name avoids a
 * leading underscore, which is reserved at file scope. */
extern const uint8_t sis_level_data[];

/* The $1D35F data run's base, aliased without the leading underscore
 * by cartdata.S. Every ROM table this file names inside that run is
 * written as this plus a delta. */
extern const uint8_t sis_cartdata_1d35f[];

const struct sis_level board_level = {
    .level = SIS_LEVEL_ADDR,      /* $16ECA */
    /* The relocated table, by name. Not $2BE00 - that is our own code
     * now - and not a cast either: the field is a pointer, so this is
     * an ordinary address constant. */
    .rectab = sis_level_data,
    /* By symbol plus offset, not by absolute. These live inside the
     * $1D35F data run, which cartdata.S places and could place
     * anywhere; only the delta from its base is a fact about the
     * ROM. */
    .tab662 = sis_cartdata_1d35f + (0x239A0u - 0x1D35Fu), /* $16EEC */
    .tab664 = sis_cartdata_1d35f + (0x239ACu - 0x1D35Fu), /* $16F1E */
    .lvlrec = SIS_LVLREC_ADDR,    /* $16ED0 */
    .cell662 = 0x400662u,   /* $16EF2 */
    .cell664 = 0x400664u,   /* $16F24 */
    .srchbase = 0x40065Au,  /* $16F34, from lvlrec+$26 */
    .total = 0x40097Cu,     /* $16F4A, from lvlrec+$10 */
    .bank = &sis_board_access
};

/* $1A444's build set, the one that paints. Its loop is the point:
 * source $400A9C advancing 352 bytes a row, destination $A00000 plus
 * rowtab[row], handed to $1A9CC - which a writer diff named as the
 * real machine's playfield painter.
 *
 * SEVERAL CELLS HAVE TWO NAMES HERE and that is the ROM's doing, not
 * a duplication: `armsel` is the level word board_level calls
 * `level`, `armword` is its `cell662`, and the search base is its
 * `srchbase`. One cell, two readers, the same shape $40098C and
 * $4003BC already have.
 *
 * `cellend` at $401C48 is where sys1.ld pins the sound latch, so the
 * cell block runs right up to it - which is also why that ASSERT in
 * the linker script matters. */
/* Exported rather than static, like board_setupm and board_olist:
 * these are complete and verified, and must not be deleted for being
 * temporarily unattached. */
const struct sis_build board_build = {
    .lvlrec = SIS_LVLREC_ADDR,    /* $1A44C */
    .cells = SIS_CELLS_ADDR,     /* $1A452, and the painter's source */
    .cellend = 0x401C48u,   /* $1A642, the second clear's bound */
    .refs = SIS_REFS_ADDR,  /* $1A466; $18FD0 writes it */
    /* The four ROM tables by symbol plus delta; the rest are work
     * RAM and stay offsets. */
    .armtab = sis_cartdata_1d35f + (0x24994u - 0x1D35Fu),  /* $1A4DC */
    .armsel = SIS_LEVEL_ADDR,     /* $1A4D6, the level word as index */
    .armword = 0x400662u,   /* $1A5A6 */
    .rowtab = sis_cartdata_1d35f + (0x1EB3Au - 0x1D35Fu),  /* $1A60C */
    .playfield = B_PLAY,    /* $1A618, added before the painter */
    .beat = B_HEART,        /* $1A4F8 */
    .paint = {.lvlrec = SIS_LVLREC_ADDR,
              /* $1AD54's only ROM table */
              .steps = sis_cartdata_1d35f + (0x1ECEAu - 0x1D35Fu),
              .cells = SIS_CELLS_ADDR,
              .bank = &sis_board_access},
    .tclass = {.keyptr = SIS_LVLREC_ADDR,
               /* $1AA38's only ROM table */
               /* The search bounds that used to sit here, $40065A and
                  $40065E, are sis_tsearch_bounds in the generated map:
                  the ROM reads them absolutely and a context field
                  cannot be an absolute address. $1A47A and $1A484. */
               .difftab = sis_cartdata_1d35f + (0x1EC28u - 0x1D35Fu)},
    .bank = &sis_board_access
};

/* ---- $11452, arm 1's setup pass ---- */

/* The display-list builder board_rsp.c carries. */
extern const struct sis_28ca6 board_olist;

/* $11428's clear-down. The only field that was open is `text`, and
 * $28C7E settles it without a guess: the ROM pushes just the row and
 * reaches the layer through BIOS $21E, so there is no cartridge-side
 * base - but the loop bounds it at `cmpiw #1920,%d2`, and 1920 cells
 * of two bytes is $F00, exactly B_VIDEO through B_VIDEND. bios_tpoke
 * models that service by writing mem[base + index*2] itself, so the
 * base it wants is the layer's own $A03000. */
static const struct sis_11428 board_clear = {
    .mem = SIS_MEM,
    .play = B_PLAY,
    .desc = &board_desc,
    .text = B_VIDEO,
    .olist = &board_olist,
    .tick = (volatile uint8_t *)B_TICK,
    .counter = (volatile uint8_t *)B_HEART
};

/* $10456's thirteen cells for thirteen fields, the same one-to-one a
 * sweep of $1B12A gave. Every one is cited to the instruction that
 * names it rather than to the field's own name, because the names are
 * what misled us twice this week.
 *
 * const, and the signature changed to match: the routine reads all
 * thirteen and writes only THROUGH `mem`, so this lives in ROM. A
 * mutable copy would want 52 bytes of .bss and there are 20. */
/* board_slotreset was here, thirteen fields transcribed off $10456's
 * own instructions. Every one of them is now a map cell that
 * sis_slotreset reads directly - see tools/memmap.py, where eight were
 * added for exactly this - so the context, its ROM bytes and the
 * `.reset` field that pointed at it are all gone.
 *
 * ITS `tab_base` CARRIED THE BUG. The comment said "$104A4 moveal
 * #$40098C,%a0, stride 12" and the port indexed from $40098C, but
 * $104AA is `move.b #-1,(0xa,A0,D0.l)`: the extension word $080A puts
 * the writes at $400996 and $4009A2. Naming the cell is what surfaced
 * it, because the displacement has to be written down somewhere the
 * field name cannot hide it. */

/* NO AUDIT STAGING RECORD, and the shortfall is SIXTEEN bytes rather
 * than the record's whole size, which an earlier version of this note
 * got wrong. bios_audit is 36 bytes - an entry long, seven argument
 * longs and a count - and .bss runs $401C4C to $401CEC against a
 * limit of $401D00, so there are 20 bytes of slack and it misses by
 * 16.
 *
 * THE LIMIT IS NOT ARBITRARY AND THE STACK CANNOT MOVE UP. $401F00 is
 * where the BIOS's own RAM begins - B_BIOS_LIMIT is named for exactly
 * that boundary, and B_BIOS_TAB, _DEST, _FLAGS, _ATTR, _ZERO, _LIVE,
 * _MODE, _REC and _CTL all live above it, through $401FFC. Our
 * cartridge calls into the BIOS, so those are live cells and not
 * spare RAM; the $200 below them is the stack's working room. The
 * answer sys1.ld gives - make context tables const so they land in
 * ROM - is the only one available.
 *
 * So the fold is declined and counted until 16 bytes can be found. */

/* $11452, wired as far as its own addresses go and declining the six
 * sub-contexts it reaches that this board has no context for. Until
 * today that was impossible: the routine called all seven unguarded,
 * so a board could not wire setupm without also wiring the clear-down,
 * the scatter, the high-score pass, the slot reset, the level builder
 * and the whole prep chain in one step. The gates make it
 * incremental, and the declines make the remainder visible.
 *
 * check-writers is what put this routine next in line: $11452 is the
 * only writer of $400394, $400396 and $4003E2 that the real machine
 * has and we did not, once $117B2 landed.
 *
 * `lvl` and `blit` are not gated and do not need to be: this routine
 * writes THROUGH lvl rather than calling it, and the blit is the
 * BIOS's own staging record.
 *
 * Addresses: every cell is one the struct's own comments name, with
 * ptrtab read off $11530 - the long immediate two instructions before
 * the $011552 compare - and row_src/row_dst off machine.h's note that
 * the board's $17044 source is $19F04 and its destination $A00116,
 * which is the status bar. */
const struct sis_11452 board_setupm = {
    .mem = SIS_MEM,
    .state = B_SETUP,
    .timer = B_TIMER,
    .count = B_F3E4,
    .jingle = B_F3E6,
    .e2 = B_F3E2,
    .f460 = B_F460,
    .toggle = SIS_LEVEL_ADDR,
    .ptrcell = 0x400446u,
    .f396 = B_F396,
    .master = B_MASTER,
    .opt = B_F3DC,
    .slots = B_SLOTS,
    .w0 = B_W0,
    .ptrtab = 0x1D364u,  /* $11530 */
    .sndtab = 0x1EFAAu,
    .copy0 = 0x22D26u,
    .copy1 = 0x22D32u,
    .snd_dis = B_F3B8,
    .snd_latch = B_SND_LATCH,
    .qc = B_F408,
    .qcap = B_QCAP,
    .rng = (uint16_t *)B_RNG,
    .audit = NULL,    /* $2A24's fold, declined; see above */
    .blit = &board_blit,
    .clear = &board_clear,
    .scatter = NULL,  /* $18CD2, declined */
    .hs = NULL,       /* $11FF8, declined */
    /* NOT board_level and board_build, and the reason is the image
     * rather than the contexts. Both are fully mapped - every field
     * cited to an instruction - and attaching them faults the board:
     * 40 address errors from frame 509, each reading $FFFFFFFF.
     *
     * `rectab` is $2BE00, a table of level-record pointers. The real
     * ROM holds $2BEE2, $2C54C, $2CD9E and $2D648 there; OUR image
     * holds `ff 60 59 8f 48 e7 30 3e` - the second long is a movem.l,
     * which is to say our own compiled code. $2BE00 is in region B2
     * and our .text_c occupies it.
     *
     * So the level data is genuinely absent, unlike the $1F1CA ramp
     * which turned out to be present: tools/extents.py cuts only
     * $1D35F-$251DD, and the records at $2BEE2 and up are past it.
     *
     * NOTHING HERE IS PINNED, AND TWO EARLIER VERSIONS OF THIS NOTE
     * SAID OTHERWISE. The first claimed we would have to be
     * byte-exact with the original; the second claimed the blob's own
     * pointers fix its address. Both treat extracted bytes as
     * immovable, which is the mistake.
     *
     * THE BLOB IS AN ARRAY AND ITS START IS A SYMBOL. $2BEE2's +$08
     * holding $2C1EA does not mean "address $2C1EA", it means "blob
     * start plus $3EA". So the extractor emits each in-blob pointer
     * as `_level_data + (value - $2BE00)` and the linker resolves it
     * wherever the section lands; `rectab` is then &_level_data and
     * no absolute survives.
     *
     * THE BANK-WINDOW POINTERS STAY ABSOLUTE, and that is the one
     * distinction that matters: $2BEE2's +$00 is $819B4 and its +$26
     * is $81874, both in the $80000 Slapstic window. Those are
     * hardware, not array, so only longs landing inside the blob's
     * own range get relocated.
     *
     * Which fields are pointers is known rather than guessed, because
     * this port reads them: +$08, +$0C, +$1C and +$20 are in-blob,
     * +$00 and +$26 are bank-window. */
    /* Still not attached, and the reason has moved on. The level data
     * is in the image now and relocates correctly - _level_data lands
     * at $155F0 and its table reads $156D2, $15D3C, $1658E, $16E38,
     * each the symbol plus its delta. What faults now is the BANK.
     *
     * sis_stage_access only RECORDS: entry, arg, n++, and no call. So
     * $16EC6's two stagings and $1A444's and $1AD54's never switch
     * the Slapstic, and the level record's bank-window pointers -
     * $819B4 at +$00 and $81874 at +$26 - read whichever bank happens
     * to be live. That is the $FFFFFFFF the address error at $312 is
     * dereferencing, 40 of them from frame 555.
     *
     * The fix is for staging to ACT on a board while still only
     * witnessing on a host, which is the null-gate idiom this file is
     * full of - except that sis_accessreq is 12 bytes of .bss and the
     * two contexts it would carry are 8 more, against 8 left. So it
     * wants a design pass, not a patch. */
    /* Traced, not guessed this time. Attaching these faults at frame
     * 549, and the chain is:
     *
     *   $256E0 in sis_lvltable does `MOVE.W (A4)+,$0(A3,D1.L)`
     *   A3 came from $256DC, `MOVEA.L $0(A2,A1.L),A3`
     *   A2 came from $256D6, the level record's +$04 - which is
     *   $8079C, a pointer into the $80000 Slapstic window
     *
     * So the destination of that write is read out of the bank
     * window. With $400474 at zero the record did not exist and none
     * of this ran; with the level data in place it does, and if the
     * live bank is not the one the ROM would have selected, A3 is
     * garbage and the write lands anywhere. The machine ends up in
     * user mode with a7 at zero, which is why the visible symptom is
     * an address error at the BIOS handler's RTE.
     *
     * The earlier note here blamed $16EC6's own staged bank calls.
     * That was inference; this is the trail. The staging is still
     * only a witness - sis_stage_access records and never calls - so
     * the conclusion lands in the same place, but by the route the
     * machine actually took.
     *
     * NEXT: confirm the bank is wrong rather than assuming it. Read
     * the fingerprint at $81924/$81986/$81008/$80650 here and on the
     * real machine when $16EC6 runs, and compare. */
    /* STILL DECLINED, and the trail is now evidence rather than
     * inference. Wiring both halves faults the board at frame 326:
     * our own sis_1abd4, word read at the ODD $81899, supervisor.
     * The 576 records after it are the handler re-faulting on its
     * own frame; only the first says anything.
     *
     * WHAT IT IS NOT. Not the staged accesses - they perform now and
     * the fault is unchanged. Not the relocated data either: the
     * search bounds at $40065A and $40065E are $81874 and $819B2 on
     * BOTH boards, the record's +$26 they came from is $81874 on
     * both, and the pointer table relocates correctly - entry 0 is
     * sis_level_data+$E2 and the two abandoned slots point at level
     * one.
     *
     * WHAT IT IS. terrain.h says $1ABD4 faults on an ABSENT key by
     * design, and that its only caller derives a key from a walk
     * that has already matched. Ours misses, so the search walks off
     * its own table and reads an odd address - faithful behaviour
     * for a miss that should not be happening.
     *
     * THE ONE MEASURED DIVERGENCE. Both boards hand the search the
     * same keys for 370 calls, compared one by one, every one in the
     * $F03A-$F040 family. Our 371st passes $0050 where the real
     * board's stays in family. $0050 is not computed: terrain.c:196
     * is a quick exit that takes a first word which is non-zero and
     * under 4096 as the key verbatim. So the key is a CELL of the
     * tilemap staging grid, and the question is what put 80 in it.
     *
     * WHAT IS RULED OUT, each by measurement rather than reading:
     *
     *   - the staged accesses: they perform now, fault unchanged;
     *   - the relocated data: the level record matches the real
     *     board field for field, identical or relocated by exactly
     *     -$16924, and the pointer table relocates correctly;
     *   - the wiring: ten addresses read back off the ROM's own
     *     literals - $1A44C, $1A452, $1A466, $1A47A, $1A484,
     *     $1A4D6, $1A4DC, $1A5A6, $1A60C, $1A618;
     *   - the layout: $400A9C is both a 25-record block at stride
     *     $56 and the grid walked at stride $B0, and the ROM does
     *     the same - base and stride checked against $1A452 and
     *     $1A5E4. The reuse is the design;
     *   - the call order: $10456, then $16EC6, then $10504, the
     *     ROM's own order at $11544/$1154A/$1155C;
     *   - the clears: the per-pass one at terrain.c:479 is $420
     *     longs, exactly the 24-row grid, matching $1A4C4, and the
     *     trailing one at terrain.c:547 matches $1A642;
     *   - a foreign writer, at the cells checked: with the build
     *     live and both boards stopped at frame 320, $400B0A takes
     *     one write each from the BIOS clear, the BIOS word fill,
     *     $10392's armreset and the build's own per-pass clear, on
     *     BOTH sides. Identical.
     *
     * TWO STORIES DIED HERE and are recorded so they are not redug.
     * A slot index "left behind" for the classifier to read: the
     * grid is cleared before every paint, so nothing survives to be
     * read, and the snapshot that suggested it was not event-aligned
     * - ours had faulted and run on to the frame cap. And a foreign
     * writer: the PCs that looked unmatched, $10430 against $25242,
     * are the same routine in two images. CANONICALISE EVERY
     * CROSS-BOARD PC THROUGH tools/callmap.py; raw PCs from two
     * images are not comparable and have now misled this trail three
     * times.
     *
     * NEXT, and the method that has actually worked: pick an
     * observable both boards produce, collect the sequence on each,
     * and find the first index that differs - which is how the key
     * divergence above was found. The observable here is the grid
     * itself, sampled at the SAME EVENT: stop both at the Nth entry
     * to the classifier and diff $400A9C upward. Ours faults partway
     * through row 17, so bisect N over 1..16 for the first row that
     * differs, then the cell inside it, and only then watch that
     * cell. `make ramaudit` lists the other claimants on whatever it
     * turns out to be. */
    .level = NULL,
    .build = NULL,
    .prep = NULL,     /* $10504, declined; the whole round chain */
    .loader = &board_loader,
    .row_src = 0x19F04u,
    .row_dst = 0xA00116u,
    .pend = &sis_board_pending,
    .tick = (volatile uint8_t *)B_TICK,
    .counter = (volatile uint8_t *)B_HEART
};

/* ---- $117B2, the cartridge's own top level ---- */

/* The builder set board_rsp.c carries. board.c is where $117B2's
 * other sub-contexts live, so the references cross this way. */
extern const struct sis_btables board_btables;
extern const struct sis_ext_tables board_ext;
extern const struct sis_bpage board_bpage[2];

/* $117B2 is what the real cartridge runs as its main loop, and
 * check-writers says so in the sharpest way available: every write our
 * FSM block is missing comes from this routine, $11452, $10504 or
 * $28788, and $40039A is the one that explains the rest. $117B2 sets
 * that latch once a frame - 707 times over an 1800-frame window - and
 * $28788 clears it 712. Our sis_28788 is a correct port that guards
 * its work on `if (mem[v->latch] != 0)` at $2879E, so with nothing
 * setting the latch the frame counter never advances, `hscroll` never
 * takes `vscroll`, and $4003AE never picks up `flip`. One missing
 * handshake under a column of symptoms.
 *
 * `setup` is board_setupm above, wired as far as its own addresses go
 * and declining the six sub-contexts beneath it. Every other
 * sub-context here was already wired for something else, which is the
 * only reason this context could be built at all.
 *
 * The frame body does its own waiting - twice when `c16` is clear and
 * once when it is set, with `f39a` set between - so a caller must not
 * pace around it. sis_board_pace exists for the loop that does not
 * run this. */
static const struct sis_117b2 board_117b2 = {
    .mem = SIS_MEM,
    .f3f4 = B_DEAD,      /* the prologue clears these three */
    .f3f2 = B_SEEN,
    .heart = B_HEART,
    .attract = B_MASTER,
    .f3e4 = B_F3E4,
    .round = SIS_LEVEL_ADDR,
    .f392 = B_SETUP,
    .c16 = B_TICK,
    .c14 = B_C14,
    .snd = B_F768,
    .flags = 0x40076Au,
    .coin = 0x400010u,
    .f39a = B_F39A,      /* the latch $28788 is waiting for */
    .snd_dis = B_F3B8,
    .snd_latch = B_SND_LATCH,
    .opt = B_OPT_AE,
    .buildb = B_F3E2,
    .boot = &board_boot,
    .cold = &board_cold,
    /* NOT board_setupm, and the attempt is worth recording. Attaching
     * it reboots the board on a loop: master reaches 1 at frame 300
     * with the audit fold declined, and by frame 400 the pending
     * record - which lives in .bss - is back to zero entries with no
     * exceptions taken and the PC still in the cartridge. That is a
     * watchdog reset, and it repeats.
     *
     * A DECLINE IS ONLY SAFE WHERE THE CALLER DOES NOT NEED THE
     * EFFECT. For a leaf it is: sis_hitbox and the tile decode are
     * declined all day and the caller carries on. $11452's setup pass
     * is not a leaf - it frame-waits and loops until the work its
     * sub-contexts do has happened, so declining six of them leaves
     * it spinning and the watchdog ends the frame loop. The gates
     * make the gap visible; they cannot make it harmless.
     *
     * So this stays null until `clear`, `reset`, `level` and `prep`
     * are real. board_setupm is kept and exported rather than
     * deleted: its thirty addresses are verified and would otherwise
     * have to be found again. */
    .setup = &board_setupm,
    .master = &board_master,
    .vstage = &board_vmode,
    .bt = &board_btables,
    .xt = &board_ext,
    .pg = board_bpage,
    .list = (uint8_t *)0x4003BCu,
    .count = (uint16_t *)0x400406u,
    .rand_state = (uint16_t *)B_RNG,
    .pend = &sis_board_pending,
    .tick = (volatile uint8_t *)B_TICK,
    .counter = (volatile uint8_t *)B_HEART
};

/* ---- $1ACE0, the BIOS's cartridge self-test hook ---- */

/* The bank word $1ACF4 asks for each pass. Same shape as
 * board_rsp.c's: the window read is discarded and the table read
 * carries the bank. */
static const struct sis_accessword board_selfbank = {
    .mem = 0x00000000u,
    .window = 0x080000u,
    .table = 0x080080u
};

/* slots.c reaches $2FFB8 through this rather than naming it, so a
 * host binary linking slots.c does not have to link machine.c and
 * everything machine.c calls. */
static void board_selftest_select(int bank)
{
    (void)sis_2ffb8(&board_selfbank, (int16_t)bank);
}

/* bankstep is 0 BECAUSE this is a board: the four banks answer at
 * one address range and `select` is what moves between them. A host
 * fixture is the other way round - see struct sis_1ace0. */
static const struct sis_1ace0 board_selftest = {
    .mem = SIS_MEM,
    .window = 0x080000u,
    .bankstep = 0u,
    .watchdog = B_WDOG,
    .select = board_selftest_select
};

int sis_board_selftest(void)
{
    return sis_1ace0(&board_selftest);
}

void sis_board_top_boot(void)
{
    sis_117b2_boot(&board_117b2);
}

void sis_board_top_frame(void)
{
    sis_117b2_frame(&board_117b2);
}

void sis_board_frame(void)
{
    /* Read through a direct volatile cast, not the membus
     * accessor: going through rd_w would index a NULL base inside
     * this translation unit, where cppcheck can see the literal and
     * is right to object. Same reason sis_board_entry's writes are
     * spelled this way. A uint16_t load is the move.w the ROM uses,
     * big-endian by the CPU. */
    uint16_t state = *(const volatile uint16_t *)B_MASTER;

    sis_board_state = state;
    /* $011034 bounds the jump table signed, so sis_1101e itself
     * ignores anything outside 0..6; the shift below would be
     * undefined for a wide state, so bound it here too. */
    if (state > 6u || (SIS_BOARD_STATES & (1u << state)) == 0u) {
        sis_board_unwired = state;
        ++sis_board_unwired_n;
        return;
    }
    sis_1101e(&board_master);
}

/* The frame wait main's loop uses, on the BOARD's pacer cells.
 *
 * It has to be these and not main's own bytes. $28788's deadman
 * compares $4003F0 against $4003F2 and calls sis_deadman after 21
 * frames with no change, and sis_deadman spins without petting the
 * watchdog so the board reboots. $4003F0 is bumped by the frame
 * pacer itself - that is what $28DEA does - so a loop pacing on
 * private bytes leaves the heartbeat frozen the moment the cold
 * boot stops doing the waiting.
 *
 * Measured: with main on its own bytes the cold boot returned at
 * frame 286, main's loop ran about 29 frames, and the watchdog
 * reset the machine at 315. */
void sis_board_pace(void)
{
    sis_frame_wait((volatile uint8_t *)B_TICK,
                   (volatile uint8_t *)B_HEART);
}

void sis_board_vblank(void)
{
    sis_10116(SIS_MEM, &board_vbl_entry);
}

void sis_board_boot(void)
{
    /* Only the level table is built here now; the arm reset and
     * the palette clear are ROM initializers. */
    /* NOTHING IS BUILT HERE ANY MORE. This assembled board_lvl, and
     * that context is gone: sis_lvltable takes the level and reads
     * both of its tables out of the map, the way $26B2A carries them
     * as immediates. The arm reset and the palette clear were already
     * ROM initializers. */
    /* No `.tail`: sis_tabtail reads $B00000 and $1FBD0 out of the map,
     * which is where $26B10 has them as immediates. */

    /* No stack copy any more: with the latch at a fixed address
     * every field of board_cold is a compile-time constant, so the
     * context is used straight out of ROM. */
    sis_1464a(&board_cold);
}
