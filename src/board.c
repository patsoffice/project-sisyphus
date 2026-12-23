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
#include "machine.h"

#include <stdint.h>

#include "frame.h"
#include "records.h"
#include "spawn.h"   /* struct sis_plantrec */
#include "collide.h"
#include "phys.h"
#include "respawn.h"
#include "tile.h"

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
#define B_BOBJ SIS_DRIVEREC_ADDR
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
static const struct sis_13068 board_drive = BOARD_DRIVE;


/* board_pal was here: an image, B_PALETTE and a count of 512. All
 * three are sis_palette in the generated map now, and sis_palclear
 * takes nothing - the same shape the ROM's $121A6 has. */

/* ---- the const contexts, all of which land in ROM ---- */

static const struct bios_reg board_reg = {
    B_BIOS_TAB, B_BIOS_FLAGS, B_BIOS_DEST,
    B_BIOS_ATTR, B_BIOS_ZERO, B_BIOS_LIVE
};

/* The nested video triple is gone: bios_vaddr names those three cells
 * itself now, so bios_erase carries only its own two. */
static const struct bios_dereg board_dereg = {
    B_BIOS_TAB, B_BIOS_FLAGS,
    {B_ADV, B_BIOS_LIMIT}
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

/* No leading SIS_MEM: these routines read their cells absolutely. */
static const struct sis_1464a board_cold = {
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
     * field removed from struct sis_1464a, and board_arms has now
     * followed it - sis_armreset takes nothing. A POSITIONAL list and a
     * struct have to be kept in step by hand: drop one without the
     * other and every field after it shifts silently. */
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


static const struct bios_state board_bios = {
    B_BIOS_CTL, B_BIOS_CRED, B_BIOS_SPARE,
    B_BIOS_TICKS, B_BIOS_STAMP, B_BIOS_ACCT
};

/* seam stays null: only reached while SERVICE is held. */
static const struct sis_svc board_svc = {
    .statew = B_MASTER, .nplay = B_F396, .rec = B_SLOTS,
    .flagb = B_F3B2,
    .bios = &board_bios
};

/* board_bobj stood here with {B_BOBJ, B_F3E2} - SIS_DRIVEREC_ADDR and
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
    .sndw = B_F3EA, .sndflag = B_F3EE,
    .heart = B_HEART, .seen = B_SEEN, .dead = B_DEAD,
    .build = B_F3E2,
    .statew = B_MASTER, .w392 = B_SETUP, .w75a = B_TIMER,
    .scr_arm = B_W8, .scr_dir = B_WA, .scr_tick = B_C14,
    .snd_dis = B_F3B8, .snd_latch = B_SND_LATCH,
    .scroll = &board_scroll,
    .anim_a = &board_anim_a, .anim_b = &board_anim_b,
    .tick = &board_vtick,
    .pclock = &board_pclock,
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
    sis_100e0(&board_boot, &board_vmode);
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

/* The three display cells every packer in the frame publishes
 * its point through: $400690 and $400692 take the slot's x and
 * y, $40097E is the scroll reference the pack subtracts. Named
 * once here because four contexts below want the same three. */
#define B_G690 (SIS_PUB_X_ADDR)
#define B_G692 (SIS_PUB_Y_ADDR)
#define B_H97E 0x40097Eu

/* $189E2's text walk WIRES NOTHING NOW. The gate is INVERTED from
 * $1912C's, which reads the same $400394 word: this one runs only while
 * that word is zero, so it is live in attract and dead in a round -
 * worth keeping written down even though no closure carries it any
 * more. The three cells it took are the level word, sis_hudrec and
 * B_F396, all map cells the ROM holds as immediates.
 *
 * `.pos` had gone earlier: sis_textpos reads $400690, $400692 and
 * $40097E out of the map, which is where $18A1E has them as literals.
 * The B_G690/B_G692/B_H97E macros stay - board_isopack and
 * board_recwalk's `.pub` triple still take them. */

/* `board_acid` HELD ITS LAST FIELD AND IS GONE. It read: "`move.slot`
 * is left zero on purpose: the ROM hands the record itself to the
 * mover, so sis_1725a fills that field per call. The mover's own base
 * and count are the PLAYER table and its count, not the acids': $1D242
 * scans the players to decide which one a acid chases."
 *
 * All of that was true and all of it was ALSO the mover's own: $1D242
 * holds the player base and count as absolutes, which the Ghidra
 * decompile shows as `&DAT_00400018` and `_DAT_00400396`. So the board
 * was staging B_SLOTS and B_F396 into fields nothing read, and $17230
 * through $1725A is now wired by nobody. */

/* The shared enemy-movement tables, wanted by every mover the
 * frame reaches. `base` and `cnt` are the PLAYER table and its
 * count - what an enemy chases - while `rec` is the enemy record
 * table itself. The three ROM tables are the collision bitmap at
 * $24496, which $19460 indexes by cell row and tests by column
 * bit, and the two step tables $19976 walks. */
/* `board_foe` AND B_T789RECS ARE GONE, and with them the last mention
 * of struct sis_foe anywhere. It had held eight fields and lost every
 * one to a callee's own immediate or an already-named cell: the solid
 * map and the two step tables are sis_solidmap/sis_stepx/sis_stepy,
 * which $1949C, $19984 and $1999C each load for themselves; the record
 * array is $193D8's; `base` and `cnt` were the long-named slot table
 * and its count word; and the RNG seed is the rand routine's own
 * absolute at $13AA2.
 *
 * IT WENT UNREFERENCED BEFORE IT WENT AWAY, which is the part worth
 * recording: `board_recwalk` had been its only reader, and when that
 * went the descriptor stayed behind staging eight addresses for
 * nobody. The build never said so - a `static const` struct that
 * nothing reads draws no warning under -Wall - and wirecheck DID,
 * every run, as "NO ROM ENTRY". That report was right and sat unread.
 *
 * TYPES 7, 8 AND 9's nine records on a $28 stride were what B_T789RECS
 * named, after being B_FOERECS - a second thing called "foe" when the
 * Marble Munchers are TYPE 4 at $401302 and this array is not them.
 * The three types share one set of record pointers at $1F096, so the
 * name said the types rather than guessing what they hold; dchain.h's
 * "seed records" is $18FFA's framing of the same bytes, and
 * cycles_planted.rhai's T789_REC is the same $401890 again.
 *
 * The chain is worth recording even now that nothing here spells it,
 * since every step is a stride times a count: from sis_cells at
 * $400A9C, 25 x $56 drive records reach $401302, 4 x $60 reach
 * $401482, 7 x $42 reach $401650, 36 x $10 wave records reach $401890
 * - and 9 x $28 from there lands on $4019F8, type $0F's base. */
#define B_RNG 0x4003A6u

/* $1912C's record walk, gated on $400394 holding 4 - the inverse
 * of the text walk above, so the two are never both live. It is
 * wired by nothing and declined by nobody: see sis_1912c's own note
 * in dchain.h for why it takes no context at all. */

/* The spawn-record tables. The queue is the same $4003BC the
 * display list sorts and $18F46 unqueues from, so a spawn that
 * is torn down gives its entry back to that one queue. */
#define B_QUEUE SIS_DLIST_ADDR
#define B_QEND 0x4003DBu
#define B_BTAB SIS_IDMAP_ADDR

/* board_spawn STOOD HERE and held nine addresses, then five. The
 * record-box tables $1B12A picks between on the record's TYPE
 * byte went first - every one is one of its own operands - and
 * the five that were left are three of $18E6C's operands and two
 * bounds it computes with `lea`. See src/slots.h. */

/* board_isopack stood here with {B_G690, B_G692, B_H97E}. struct
 * sis_18972 is gone: those are the display pair and the height word,
 * and sis_18972 is the fourth routine to stop being handed them. */

/* $1844A's wave driver, gated on $400394 holding 3. The 36
 * stride-$10 records at $401650 are the same ones the hitbox
 * tables above read at +4 and +6. */
/* No `.gate`, `.arm`, `.recs` or `.mem`: the level word, the arm byte,
 * the 36 row records and everything sis_unqueue touches are reached
 * absolutely now. `.pack` is gone with struct sis_18972. */
static const struct sis_1844a board_wave = {
    .idtab = 0x242F6u,
    .ptr764 = SIS_RAM_764_ADDR,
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
    .rng = (uint16_t *)B_RNG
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

/* FORWARD, NOT EXTERNAL: board_19baa is defined further down this
 * same file and board_helper's `.pub` below is its only reader, so
 * the declaration is here to order the two and the object is static.
 * It was `extern` because the closure lived in board_rsp.c. */
static const struct sis_19baa board_19baa;
extern const struct sis_foetick board_foetick;
extern const struct sis_251de board_251de;
extern const struct sis_13ee6 board_13ee6;

static const struct sis_12fd0 board_helper = {
    /* The four recctl cells used to follow here - $400974, $40075C,
     * B_QUEUE and B_BTAB, the first two as literals. sis_recctl reads
     * all four out of the map now, and so do the SIX this closure
     * carried above them: the level word, B_SLOTS, B_F396, the drive
     * base, and the two flags. `mem` went with them. */
    /* $1D854 is 22 bytes into the script at $1D83E, on a SPAWN. It
     * stays the ROM's own copy rather than becoming sis_script_plant:
     * sis_ptrmatch compares a record's script_src against the pointers
     * in the spawn tables, and those are still the ROM's while this
     * build substitutes rather than replaces. */
    .plant = {(const uint16_t *)(const void *)SIS_AT(0x1D854u), 0x1F016u},
    /* $11AC2's dbf runs its $41 immediate one past, so $42. */
    .copy = {0x40076Eu, 0x1D370u, 0x42u},
    .drive = &board_drive,
    .declined = &sis_board_drive_declined
};

static const struct sis_10fce board_frame = {
    .heart = B_HEART,
    .pend = &sis_board_pending,
    /* No `.text`: sis_189e2 wires nothing now. */
    .marb = &board_158cc, /* $158CC, wired, shell and all */
    .pub = &board_19baa, /* $19BAA, wired: flag word stays 1 */

    .helper = &board_helper,
    .score = &board_blit,
    .foes = B_FOES,
    .foe = &board_foetick, /* $1493C, wired; its fold is declined */
    .sup = &board_251de,   /* $251DE, wired; its respawn is declined */
    /* $13EE6, wired; its decode and transition are both declined
     * and its ramp reads the data hole. See board_rsp.c. */
    .scroll = &board_13ee6,
    /* No `.acids`: sis_acidall reaches the array at the address
     * $17234 states as an immediate. */
    .wave = &board_wave
};

/* Defined below, with $11452's own section: board_master needs it and
 * so does board_117b2, and it has to sit after the sub-contexts IT
 * references. */
extern const struct sis_11452 board_setupm;

static const struct sis_1101e board_master = {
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

static const struct sis_accessword board_accessword = {
    .window = SIS_SLAP_WINDOW,
    .table = SIS_SLAP_TABLE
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
        sis_2ff28();
        break;
    case SIS_ACCESS_SEQ:
        (void)sis_2bc5c((int16_t)arg);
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
    .srchbase = SIS_TSEARCH_BOUNDS_ADDR,  /* $16F34, from lvlrec+$26 */
    .total = 0x40097Cu,     /* $16F4A, from lvlrec+$10 */
    .bank = &sis_board_access
};

/* $1A444's build set, the one that paints. Its loop is the point:
 * source $400A9C advancing 352 bytes a row, destination $A00000 plus
 * rowtab[row], handed to $1A9CC - which a writer diff named as the
 * real machine's playfield painter.
 *
 * A CELL WITH TWO NAMES HERE: the search base is board_level's
 * `srchbase`. One cell, two readers, the same shape $40098C and
 * $4003BC already have.
 *
 * `armsel` AND `armword` WERE TWO MORE, and the note here called that
 * the ROM's doing. It was not. `armsel` was the level word, which is a
 * map cell; `armword` and board_level's `cell662` were one cell
 * under two names, with machine.h's `bank_out` a third, and they are
 * sis_access_idx_arg in the map now.
 *
 * `cellend` at $401C48 is where sys1.ld pins the sound latch, so the
 * cell block runs right up to it - which is also why that ASSERT in
 * the linker script matters. */
/* Exported rather than static, like board_setupm and board_olist:
 * these are complete and verified, and must not be deleted for being
 * temporarily unattached. */
const struct sis_build board_build = {
    .lvlrec = SIS_LVLREC_ADDR,    /* $1A44C */
    .cells = SIS_DRIVEREC_ADDR,     /* $1A452, and the painter's source */
    /* ONE PAST THE LAST CELL, and deliberately still a literal. The
     * map publishes SIS_SND_LATCH_ADDR for $401C48, because the latch
     * is what sits there, but this field is a BOUND: writing the
     * latch's name would tell a reader the clear stops because of the
     * latch rather than because the cells run out. An exclusive end
     * coincides with whatever follows it, which is why naming one
     * from the map is wrong even when the value is right. */
    .cellend = 0x401C48u,   /* $1A642, the second clear's bound */
    .refs = SIS_REFS_ADDR,  /* $1A466; $18FD0 writes it */
    /* The four ROM tables by symbol plus delta; the rest are work
     * RAM and stay offsets. */
    .idxtab = sis_cartdata_1d35f + (0x24994u - 0x1D35Fu), /* $1A4DC */
    .rowtab = sis_cartdata_1d35f + (0x1EB3Au - 0x1D35Fu),  /* $1A60C */
    .playfield = B_PLAY,    /* $1A618, added before the painter */
    .beat = B_HEART,        /* $1A4F8 */
    .paint = {.lvlrec = SIS_LVLREC_ADDR,
              /* $1AD54's only ROM table */
              .steps = sis_cartdata_1d35f + (0x1ECEAu - 0x1D35Fu),
              .cells = SIS_DRIVEREC_ADDR,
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
    .state = B_SETUP,
    .timer = B_TIMER,
    .count = B_F3E4,
    .jingle = B_F3E6,
    .e2 = B_F3E2,
    .f460 = B_F460,
    .toggle = SIS_LEVEL_ADDR,
    .ptrcell = SIS_CHASECUR_ADDR,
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
    .row_dst = SIS_PLAYFIELD_ADDR + 0x116u,
    .pend = &sis_board_pending,
    .tick = (volatile uint8_t *)B_TICK,
    .counter = (volatile uint8_t *)B_HEART
};

/* ---- $117B2, the cartridge's own top level ---- */

/* The builder set board_rsp.c carries. board.c is where $117B2's
 * other sub-contexts live, so the references cross this way. */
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
    .coin = SIS_RAM_010_ADDR,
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
    .window = SIS_SLAP_WINDOW,
    .table = SIS_SLAP_TABLE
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
    .window = SIS_SLAP_WINDOW,
    .bankstep = 0u,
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
    sis_10116(&board_vbl_entry);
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

/* ================= was board_rsp.c =================
 *
 * Sisyphus $19BAA board context: the publish worker's closure.
 * This is the first Track A wiring: $19BAA needs only the flag
 * word, the gate byte, the low-bits long, the ten stride-$38
 * records, the 19a40/1bb08/19e42 contexts, a full sis_respawn,
 * the unqueue tables, and the rand cell. Every address below was
 * read off the disassembly at the cited instruction, or off an
 * existing differential where cited. Fields the ROM sources from
 * a RAM cell that is constant in the reachable set carry the
 * reachable value with the writer analysis; fields no reachable
 * path reads are marked UNCONFIRMED for a future widening.
 * Reachable-set facts the notes rely on, MEASURED ON OUR IMAGE
 * rather than reasoned from the ROM's flow. After 400 frames of
 * check-ourboot: ($400394) is 0, ($400474) is 0, w($40045C) is
 * 0. That keeps $19BAA on its early return (`!= 4`) and every
 * marble slot at status 0, so no sight, ground, or script
 * interior runs here.
 * The distinction matters and this note had it wrong once. The
 * ROM reaches $400394 = 1 through $117B2's prologue at $117F0,
 * but OUR cartridge never runs that prologue: main.c calls
 * sis_board_boot, which is $1464A and not $117B2. Reading the
 * cell out of the running board is the only claim worth making
 * here; the conclusion happens to survive either way, because
 * neither 0 nor 1 is 4, but the next one may not.
 * Placement: this closure is near a kilobyte and board.c falls
 * into .text_c through the catch-all, which has room. The note
 * that stood here weighed it against .text_a's ~174 bytes free,
 * which was the choice when board_rsp.c was a separate TU; there
 * is one TU now and nothing left to weigh.
 */

static const struct sis_19baa board_19baa = {
    .lvl = SIS_LEVEL_ADDR, /* $19BB0 gates the whole worker on 4 */
    .gate762 = SIS_PLANTER_GATE_ADDR, /* $19BBA planter gate byte */
    .lo10 = SIS_RAM_010_ADDR, /* $19BC2 low-bits long, & 7 */
    /* No `.rec` here or in `.a40`: $19BD4 and $19A48 both named the ten
     * stride-$38 records at $4019F8, and the walks reach them. */
    .a40 = {
        /* $19E4A, $19E50 and $19E70's three cells are gone: the
         * display pair and the scroll reference, reached absolutely. */
        .e42 = {.sight = &sis_board_sight},
        /* `.spawn` STOOD HERE with five addresses, three of them
         * $18E6C's own operands and two bounds it computes. */
        .dis = SIS_SND_DISABLE_ADDR, /* $158AC disable word */
        /* Board-owned stand-in; ROM calls $23C directly. */
        .latch = SIS_SND_LATCH_ADDR,
        .pairs = 0x244F6u, /* $19A52 pair table, 5 pairs */
        .box = SIS_EXTAB_T0F_ADDR, /* $19AAC record-pointer table */
        .snd = 0x24500u, /* $19B76 class sound table */
    },
    /* `.pub` STOOD HERE, a struct sis_1bb08 of $400690, $400692 and
     * the quantize base. sis_1bb08 names all three itself - they are
     * instruction literals at $1BB10, $1BB1A and inside $1BB50 - so
     * the base the publish family counted from $16 into the support block
     * is nobody's to supply any more. */
    .ground = &sis_board_respawn,
    .e42 = {.sight = &sis_board_sight},
    .unq = SIS_DLIST_ADDR, /* $18F52 */
    .unt1 = SIS_IDMAP_ADDR, /* $18F70 */
    .randcell = SIS_RNG_ADDR, /* $13AA2/$13AC2 */
};

/* ---- $158CC's marble walk ---- */

/* `sis_board_marb_sst` STOOD HERE, in .bss, holding the sight scan's
 * two pieces of state for the dispatcher. The ROM holds them in RAM at
 * $40074E and $400988 and sis_sight writes both; this object was the
 * port's parallel copy, and its comment claiming the ROM "threads the
 * same pair through its own registers" was the mistake - $264BA and
 * $264C0 load the two CELLS' addresses. */

/* THE $121B8 SHELL, WIRED. It was `.shell = NULL` and the decline was
 * documented as free; the effects oracle says otherwise. With it
 * declined, substituting $158CC reported 92 bytes the ROM writes and we
 * do not - every one `our=-` rather than a different value - being the
 * whole of $400666 to $4006A7, then $40074E..$400751, $400988..$40098B
 * and the live record's deep fields. That is $121B8's output, so a
 * live marble was taking `t->declined` where the ROM calls the shell.
 *
 * TEN FIELDS, NOT THIRTY-THREE, which is what made this doable at all.
 * The struct still declares more, but collide.c reads only t.rsp, w29,
 * txt, sgt, ba3ba, hud98c, state390 and the two snapshot addresses -
 * every other member was retired as its routine learned to reach its
 * own cells, and the comments in collide.h record each one.
 *
 * TWO OF THOSE TEN STOPPED BEING FIELDS TODAY. `g69a` and `g69c` are
 * used at collide.c:1747 as ADDRESSES handed to at_put16, and they are
 * $40069A and $40069C, which the map now names sis_prev_tile_x and
 * sis_prev_tile_y. They are spelled as those cells here rather than as
 * bare literals.
 *
 * `txt` IS LEFT ZERO AND THAT IS NOT A DECLINE. sis_text is called at
 * collide.c:1828 inside `if (primary)`, and primary is provably 0 for
 * every record this context walks: shell_primary compares the slot
 * against the player bases and the two marble records at $4009A4 and
 * $400A20 are never either. The same guard covers sis_caught,
 * sis_acidhit, sis_gatehit, sis_snatch, sis_holes and sis_orient. A
 * PLAYER-side shell would have to fill it, and this one cannot reach
 * it. Declining a whole sub-struct on that reasoning is what hid the
 * velfold bug below, so: if `primary` is ever nonzero here, this field
 * is the first thing to look at.
 */
static const struct sis_121b8 board_marble_shell = {
    .t = {.rsp = &sis_board_respawn},
    .randst = SIS_RNG_ADDR,          /* $4003A6 */
    /* $29CCE's walk shares the one respawn table. Its `script` is
     * sis_script's own context and stays zero for the same reason
     * `txt` does: the paths that read it are primary-gated. */
    .w29 = {.t = {.rsp = &sis_board_respawn}},
    .g69a = SIS_PREV_TILE_X_ADDR,    /* $40069A, collide.c:1747 */
    .g69c = SIS_PREV_TILE_Y_ADDR,    /* $40069C, collide.c:1748 */
    .state390 = SIS_MASTER_ADDR,     /* $400390, read under primary */
    .ba3ba = SIS_RAM_3BA_ADDR,       /* $4003BA */
    .hud98c = SIS_HUDREC_ADDR,       /* $40098C */
    .sgt = &sis_board_sight
};

/* The witness for the one field this context cannot serve.
 * See struct sis_121b8_decline. */
struct sis_121b8_decline sis_board_shell_declined;

/* $158CC walks TWO stride-$7C records at $4009A4 and hands each
 * to the dispatcher. Both the base and the stride are the ROM's
 * own, read off $158CE as `move.l #$004009A4,D3` and confirmed
 * a second way: stepping the real board through $158CC with
 * tests/phosphor/harvest.rhai names $4009A4 and nothing else in
 * that frame.
 *
 * WHAT THE DISPATCHER NEEDS DEPENDS ON THE RECORD. $158F6 tests
 * +0x18 first and returns on 0, so a dead table reaches none of
 * the fields below. A +0x18 of 2 takes the respawn path, which
 * is `rsp` and `sight`; anything else live takes the mover and
 * then the $121B8 shell.
 *
 * THE RECORDS GO LIVE, AND THE NOTE THAT STOOD HERE SAID THEY DO
 * NOT. It read "in every state this board dispatches the two
 * records are 0: measured, not argued - $4009A4 +0x18 reads 0
 * after 2606 frames". That address is RECORD 0 only, and it goes
 * live at frame 2619, thirteen frames after the reading. Record
 * 1's status at $400A38 was already 1 at frame 2606. One address
 * was generalized to "the two records", which is how a declined
 * shell and a set of UNEXERCISED deep fields got their warrant.
 *
 * Watches on both status bytes over frames 0 to 6000 of plain
 * attract: record 1 is live 2032 to 2651 and again from 5127,
 * record 0 is live 2619 to 3469 and again from 5714, and around
 * frames 2619 to 2651 BOTH are live. A breakpoint on $01598C,
 * the `jsr $121B8` inside $158F6, stops in frame 2621 with A2 at
 * $4009A4 and that record reading status 1, mode $20 and +$6C
 * $FFFF: the fall-through path, which is the shell.
 *
 * SO `.shell` BEING NULL WAS A REAL GAP, and it is wired now:
 * board_marble_shell above, whose own note records the 92 bytes
 * the effects oracle reported while it was declined. Ten fields
 * carried it, not the thirty-three the struct declares.
 *
 * `rsp` and `sight` are not re-derived: they name
 * sis_board_respawn and sis_board_sight, the objects every board
 * that needs them points at, so one transcription serves all and
 * a correction to either reaches all. */
const struct sis_158cc board_158cc = {
    /* No `.marb`: $158CE's $4009A4 is sis_marbrec, and the walk reaches
     * its two records rather than being handed the base. */
    .mv = {
        .wbase = SIS_SLOTS_ADDR,  /* $18444 walks the PLAYER slots */
        /* A VALUE where the ROM reads w($400396). The struct
         * takes a count rather than a cell, so a one-player
         * game walks one extra record here; that record is dead
         * at +0x18 and the scan skips it, so the answer is the
         * same and only the trip count differs. */
        .nslots = 2,
        .cslots = 2,
        /* The $261D4 rescale curve, the $2861C accum bit and the
         * slot-identity flag were spelled here - the first two as
         * literal addresses. sis_dampen reads both out of the map now
         * and makes the identity test itself, and it computes the same
         * 0 this wiring asserted: marble slots never equal a player
         * base, so the ROM's test never fires for the slots this
         * mover walks. */
    },
    .rsp = &sis_board_respawn,
    .shell = &board_marble_shell,
    /* The object, not a reach into another context's innards: this
     * used to borrow board_19baa.a40.e42's embedded copy because the
     * macro left no object to name. */
    .sight = &sis_board_sight,
    .declined = &sis_board_shell_declined
};

/* ---- $1493C's foe walk ---- */

/* `sis_board_foe_declined` STOOD HERE - the witness for the fold mode
 * 2 would run, kept separate from the marble one so a decline named
 * which walk reached it. Nothing declines that fold any more; see the
 * note on board_foestep below. */

/* $1493C ticks the four stride-$60 slots at $401302 in order,
 * and owns nothing else: the count and the stride are the
 * ROM's. Harvesting $1493C with one live foe is 9275 steps and
 * names $401302 along with the player table, the count word,
 * the two publish cells and the scroll reference - the set
 * below, minus the paths that fixture did not take.
 *
 * SAME SPLIT AS THE MARBLE WALK. sis_foetick returns on a
 * +0x18 of 0 before it reads anything, and all four slots are 0
 * in every state this board dispatches: measured, $401302 +0x18
 * through +0x1C2 +0x18 all read 0 after 500 frames. So the
 * fields below are transcribed and unexercised, and the one
 * that would cost a whole sis_121b8 is declined.
 *
 * The respawn and the sight are board_19baa's again. `tab`,
 * `savex` and `savey` are the three fields no harvest reached,
 * so they carry what the header records and are the first
 * things to re-read if this walk ever goes live. */
/* $150D0's packer: the sight tables, and nothing else. The three
 * harvested cells - $400690, $400692, $40097E - are the display pair
 * and the scroll reference, which dchain_pkpack reaches absolutely now
 * along with the five other ports that build the same pack. */
static const struct sis_150d0 board_foepack = {
    .sight = &sis_board_sight
};

/* $25E7C's FOLD NEEDS NO WIRING AT ALL NOW, and the history is worth
 * keeping because it is the clearest case in this file of a context
 * costing more than it carried.
 *
 * `.d` WAS A WHOLE struct sis_121b8 - 33 fields with an embedded
 * sis_t6g and sis_proxwalk - and sis_velfold read exactly ONE of them,
 * `eef8`. $1EEF8 is referenced at $25EE4 and $25EF6, both inside
 * FUN_00025e7c, and the map already carried it as the rescale curve
 * because $261BC reads the same table. Everything else in that
 * routine is arithmetic on the record.
 *
 * BECAUSE IT COST A WHOLE sis_121b8 IT WAS DECLINED, AND DECLINING IT
 * WAS A REAL BUG. $14E92's catch scan copies the marble's own
 * velocity into a foe and sets mode 2, so the next tick ran foe_step,
 * skipped this fold, and left the foe carrying undamped marble
 * velocity: Marble Munchers flew. It cost the $14966 substitution a
 * revert (212e44a) before the field was looked at.
 *
 * SO THE DECLINE WAS NEVER A TIDY GAP - it was 32 unread fields
 * hiding one that mattered. The routine takes a record and a mode
 * now; there is no pointer to wire, nothing optional, and nothing to
 * count. */
const struct sis_foestep board_foestep = {
    .slots = SIS_SLOTS_ADDR, /* harvest: the player table */
    .count = SIS_NSLOTS_ADDR, /* harvest */
    .avail = SIS_NSLOTS_ADDR + 0x1u, /* the byte beside it */
    .foes = SIS_ACTORREC_ADDR,  /* harvest, and $1493C's own literal */
    .sdis = SIS_SND_DISABLE_ADDR,  /* $158B0 disable word */
    .slatch = SIS_SND_LATCH_ADDR, /* stand-in */
    .lvl = SIS_LEVEL_ADDR,
    .none = 0u,         /* sis_waynear ignores it */
    .rsp = &sis_board_respawn
    /* `.d` AND `.declined` STOOD HERE. See the note above: the one
     * field of thirty-three that mattered was $1EEF8, and sis_velfold
     * reaches it itself now, so there is no pointer to wire and no
     * decline to count. */
};

const struct sis_foetick board_foetick = {
    .step = &board_foestep,
    .tab = SIS_FOEHOP_ADDR,   /* UNCONFIRMED by harvest: the chase path */
    .savex = SIS_SAVE_X_ADDR, /* UNCONFIRMED: same path */
    .savey = SIS_SAVE_Y_ADDR, /* UNCONFIRMED: same path */
    .pack = &board_foepack
};

/* ---- $251DE's player supervisor ---- */

/* The witness for the respawn it cannot perform. */
struct sis_251de_calls sis_board_251de_calls;

/* $1BBAA's guard leaf, every field read off its own
 * instructions. The harvest stops at $1BBC6 because the armed
 * flag is clear on a cold board, so only `state`, `classes`,
 * `flag` and `base` show up there; the other three come from
 * the listing. */

/* $251DE walks the player slots once a frame. Its guard leaf
 * runs unconditionally, so THAT part is exercised on this board
 * every frame rather than merely transcribed - the first wiring
 * here of which that is true.
 *
 * The respawn is a different matter. It needs a live slot whose
 * +0x20 word clears a threshold the level also gates, and the
 * slots are dead here, so `land` is null and the respawn is
 * declined and counted. `rsp` is sis_board_respawn again and is
 * only read from inside that declined path, so it rides along
 * costing nothing.
 *
 * Harvested with both slots dead, which is this board's state:
 * 599 steps, no exceptions, naming $400018, $400394, $400396
 * and $40076C with $1BBAA and $24AAE. A harvest with a LIVE
 * slot is worthless here and worth saying so - it reaches
 * $253EC, which is unported, and from there the whole frame;
 * that run blew its 300000 step budget and took an exception,
 * and its address list was the machine's, not this routine's.
 *
 * The award tables are the ones board_19baa's kill block
 * already names. */
const struct sis_251de board_251de = {
    .slots = SIS_SLOTS_ADDR,   /* harvest */
    .nplay = SIS_NSLOTS_ADDR,   /* harvest */
    .level = SIS_LEVEL_ADDR,   /* harvest */
    .state = SIS_MASTER_ADDR,   /* $253A6, the game-over word */
    .scrollx = SIS_RESPAWN_X_ADDR, /* $252AA */
    .scrolly = SIS_RESPAWN_Y_ADDR, /* $252B8 */
    /* LITERALS ON PURPOSE: these two are pub.tile_x and pub.tile_y of
     * the support block, but wirecheck proves a field by finding its value
     * in the ROM's instruction stream and cannot resolve an
     * expression with a call in it, so naming them here would trade a
     * cross-check against $252CE and $252C8 for a label. */
    .g696 = SIS_TILE_X_ADDR, /* pub.tile_x */          /* $252CE  pub.tile_x */
    .g698 = SIS_TILE_Y_ADDR, /* pub.tile_y */          /* $252C8  pub.tile_y */
    .f472 = SIS_RESPAWN_ATTR_ADDR,    /* $252E8 */
    .snd_dis = SIS_SND_DISABLE_ADDR,
    .snd_latch = SIS_SND_LATCH_ADDR,
    .accflag = SIS_SCORE_REQUEST_ADDR, /* $2861C, as the kill block has it */
    .awtab2 = SIS_AWARDDELTA_ADDR,   /* $285C2 award deltas */
    .awtab3 = SIS_AWARDLONG_ADDR,   /* $285DE award longs */
    /* .arm is gone with board_arm: sis_1bbaa names its seven cells
     * itself now, so sis_251de has nothing to hand it. */
    .land = NULL,         /* declined; the slots are dead */
    .rsp = &sis_board_respawn,
    .calls = &sis_board_251de_calls
};

/* The witness for the half this board cannot serve. */
struct sis_13ee6_calls sis_board_scroll_calls;

/* $1A668's two lookup tables, both read straight off the running
 * ROM rather than the listing: break on the decoder in attract
 * flow, and after the two LEAs at $1A678 and $1A67E the register
 * file holds A0=$2499A and A5=$249DA.
 *
 * They are NOT arguments. The caller pushes three longs - the
 * destination, the bit stream and the pen base - and the stack
 * past those holds the caller's own locals, which is what makes
 * them look like a fourth and fifth argument from the frame.
 *
 * The spans agree with how our decoder indexes them: `(code >> 4)
 * & 0x3E` reaches 62 so tA is 32 words, `(code >> 9) & 0x0E`
 * reaches 14 so tB is 8, and $2499A + $40 lands exactly on
 * $249DA, the two being adjacent.
 *
 * Both are inside the $1D35F-$251DD run tools/extents.py cuts, so
 * our image already carries them, byte-identical to the real ROM
 * at both addresses - which is incidentally the one check that
 * the run was cut at the right offset. The linker only asserts
 * its size, and a cut a byte off would shift every table inside
 * it in silence.
 *
 * tB's last four words read as ASCII - the self-test's "Game
 * Difficulty" string begins inside the 16 bytes - so the high
 * half of that mask is either unreachable or the table is
 * shorter than the mask implies. Nothing here reaches it; a
 * caller that does wants that settled first. */
static const struct sis_tilemem board_tiles = {
    .tA = (const uint8_t *)0x02499Au,
    .tB = (const uint8_t *)0x0249DAu
};

/* $2FFB8's bank word, the pair the paint half brackets itself
 * with. The window read is discarded; only the table matters. */
static const struct sis_accessword board_scrollbank = {
    .window = SIS_SLAP_WINDOW,
    .table = SIS_SLAP_TABLE
};

/* $13EE6, the scroll driver. Every address here is one
 * diff_13ee6 stages against the real ROM across nine vectors, so
 * the set is pinned harder than a harvest would pin it: a wrong
 * cell would have shown up as a disagreement there first.
 *
 * `trans` is null and counted: the transition wants a whole
 * $144E4, six sub-contexts with the placers and the seeder among
 * them, which is not a wiring question. `tiles` is wired, so the
 * decode runs for real on this board.
 *
 * AND THE DECLINED `trans` IS REACHED, CONSTANTLY, which is what makes
 * $13EE6 unsubstitutable rather than merely expensive. $14460 is the
 * `jsr $144E4` inside it - the `move.w d5,$400000` right after it is
 * machine.c's `wr_w(mem, t->scroll, d5)` - and the census enters it
 * 404 times from frame 532, against $13EE6's own 611 entries. Two
 * calls in three take the transition. wirecheck lists this decline
 * among its nine and says "confirm it before trusting it either way";
 * the summary's "(0 reachable)" means none PROVEN reachable by the
 * static walk, not none reachable. This is the measurement.
 *
 * THE RAMP IS REAL DATA AND IT IS IN OUR IMAGE. $1F1CA falls
 * inside the $1D35F-$251DD run tools/extents.py cuts and
 * cartdata.S .incbin's, so the linked ROM carries the ROM's own
 * bytes there: steps 1, 2 and 4, then 72, 168, 16 and 48.
 * Checked with objdump against the link, not assumed from the
 * section layout.
 *
 * It goes unconsulted on this board all the same, for a reason
 * one level earlier: the slot scan finds nothing live, so the
 * accumulator holds its seed and an unarmed frame returns before
 * any step is picked.
 *
 * The paint half runs whenever `rowreq` asks, decodes a row
 * through those tables and blits it, which is why ourboot plants
 * a request rather than reading a counter: with the decode wired
 * there is no decline left to count. */
const struct sis_13ee6 board_13ee6 = {
    .step = SIS_RAM_006_ADDR + 0x4u,
    .dir = 0x400004u,
    .pendw = 0x40000Cu,
    .scroll = 0x400000u,
    .total = 0x40097Cu,
    .h97e = SIS_H97E_ADDR, /* the same cell as `total`, by design */
    .gate = SIS_RAM_010_ADDR,
    .armed = SIS_RAM_006_ADDR + 0x2u,
    .rowreq = SIS_RAM_006_ADDR,
    .state = SIS_LEVEL_ADDR,
    .nplay = SIS_NSLOTS_ADDR,
    .slots = SIS_SLOTS_ADDR,
    .pib = SIS_LVLREC_ADDR,
    .tab = 0x01F1CAu,
    .rowbuf = 0x400706u,
    /* An integer-to-pointer cast rather than one off the byte
     * base, which would widen a uint8_t* and trip -Wcast-align.
     * Must name the same row as `rowbuf` above. */
    .rowbufp = (uint16_t *)0x400706u,
    .hdr = SIS_LEVEL_DIR_ADDR + 0x14u,
    .bits = SIS_TILE_BITS_ADDR,
    .pens = SIS_TILE_PENS_ADDR,
    .vram = SIS_PLAYFIELD_ADDR,
    .bank = &board_scrollbank,
    .tiles = &board_tiles,
    .trans = NULL,
    .calls = &sis_board_scroll_calls
};

/* ---- the display-list builder's tables ---- */

/* $26F3E's table set, every address verified rather than inferred
 * from its field name. Two methods, because neither alone was
 * enough.
 *
 * A HARVEST ONLY SEES WHAT EXECUTES. Four runs - attract, deep
 * attract, coined, and the trackball program - agreed on the same
 * ten addresses and no more: the queue never held more than four
 * live entries and only record types 1 and $2C ever appeared, so
 * the per-entry switch's own tables were never touched. The
 * harvest is what confirms $4003B0, $400A9C, $4003AE, $4003BC and
 * $4003DB; it is not what found the rest.
 *
 * A STATIC SWEEP SEES THE OPERANDS. Disassembling $26F3E through
 * $2822E and collecting every absolute operand finds the tables
 * whether or not their path runs, which is where $40044A, $40044E,
 * $400452, $40098C and the seven box tables come from. The sweep
 * steps two bytes at a time rather than by instruction, since the
 * disassembler reports no lengths, so it over-produces and each
 * hit was matched to the field that reads it.
 *
 * t1658 IS $401658 AND THE NAME NEARLY MISLED ME. $27E86 loads
 * $401650, adds the record index, then `lea $C(A1),A5` and reads
 * words at A5+0 and A5+2, adding $18 and $10. display.c reads
 * row+4 and row+6 and adds the same $18 and $10, so row+4 is
 * $401650 + idx*$10 + $C and row itself is eight past the base.
 * The $C in the instruction is the same cell reached from four
 * bytes further in, not a different offset.
 *
 * NOT YET ATTACHED TO ANYTHING, and here is what is left.
 *
 * $26F3E TAKES NO ARGUMENTS. $28CDC and $28CE8 are a bare `jsr
 * $26F3E` with nothing pushed, so every one of our seven
 * parameters - list, count, opt_ae, ext, pages - is an address the
 * ROM sources internally and our signature merely lifts out. An
 * earlier read of this took the stack under a $26F3E entry for an
 * argument frame and came away with $A03FFE for `list`; that was
 * residue, not arguments, and it is wrong.
 *
 * `list` IS THE QUEUE. $26F58 loads #$4003BC and walks it to the
 * $4003DB bound, and sis_sort_by permutes the same bytes, so
 * olist's `queue` and sis_build's `list` name one 32-byte table
 * with two readers - the same shape as $40098C having three.
 *
 * `count` IS $400406, settled by reading the emitter. $26F46
 * loads A4 with $1A8D2 and $27ECA calls through it, so $1A8D2 is
 * the emitter; $1A8FE reads $400406 as a WORD into D7, $1A9A0
 * bumps D7 once per emitted triplet, and $1A9C0 stores it back.
 * It is not an absolute operand in $26F3E because the cell belongs
 * to the callee. The earlier $4003B2/$4003B4 guess, from registers
 * at one natural entry, was wrong.
 *
 * sis_ext_tables WAS LISTED HERE AS OPEN, "differently: its fields are
 * arrays of pointers, not addresses, so wiring it needs a decision
 * about casting the ROM's long-tables directly rather than another
 * address hunt." It needed neither. All nine are instruction operands
 * in $1B12A and the struct is gone; sis_extents reads them itself.
 *
 * These are exported rather than static so the verified half is in
 * the build and not in a scratch file. */

/* The builder's page cursors. UNINITIALIZED ON PURPOSE, and the
 * first version of this was wrong in three ways worth recording so
 * the mistake is not made again.
 *
 * $4003F6, $4003FA, $4003FE and $400402 are not buffers, they are
 * POINTER CELLS. $1A8D6 reads them with `moveal $4003fa,%a1` - the
 * long AT the cell, not the cell - and $1A9A8 stores the advanced
 * cursors back. Wiring the cell addresses as the pointers, which
 * is what the field names invite, would have the emitter writing
 * sprite words over the four cursors themselves.
 *
 * THEY ARE PER-FRAME STATE, NOT CONSTANTS. $27028 and four
 * siblings inside $26F3E write them from the page select, and
 * measured on the board at frame 400 they hold $A0220E, $A0228E,
 * $A0230E and $A0238C - video RAM, one page base plus an offset,
 * from the four bases $A02000/$A02080/$A02100/$A02180 the sweep
 * found in the same routine.
 *
 * AND THE STRUCT IS MUTABLE, which is why sis_28ca6's field is not
 * const. sis_build reads the four cursors into its emitter and
 * fills SIS_BUILD_INDEX_WORDS entries through `ix`. An initialized
 * global here overflows CART by exactly its twenty bytes because
 * .data has no region, so it lives in .bss uninitialized.
 *
 * THE PAGE SELECT THAT FILLS IT, read off $26FC6 through $2704E:
 *
 *     d3 = ((opt_ae ^ 8) & 8) << 5        0 or $100
 *     f6 = $A02000 + d3 * 2
 *     fa = $A02080 + d3 * 2
 *     fe = $A02100 + d3 * 2
 *     ix = $A02180 + d3 * 2 - 2           $2704C subtracts the 2
 *     count cell cleared                  $27054, `clrw A3@`
 *
 * The ROM re-reads $4003B0 for this rather than keeping the word
 * it just wrote, which display.c already notes at the publish.
 * Checked against the board at frame 400, where the count was 7
 * and so every cursor had advanced $E: $A0220E, $A0228E, $A0230E
 * and $A0238C, which is the formula plus that advance to the byte.
 *
 * AND THE PORT ALREADY DOES THE SELECT - it is an INDEX, not an
 * offset. display.c picks `&pg[((opt_ae ^ 8) & 8) != 0]`, so the
 * two pages the ROM reaches by adding 0 or $200 are two array
 * elements here, and the whole thing is static after all. Bit 3
 * SET selects page 0 and clear selects page 1, which is why the
 * board measured at $A022xx: page 1 was live that frame.
 *
 * Each element is the four cursors the ROM writes plus the index
 * buffer. `ix` is A0's value at the $26FF8 fill, the buffer base;
 * `ib` is the $400402 cell, which $2704C stores two back from that
 * base and $1A8F8 loads into A4. The two-back is the ROM's and
 * diff_26f3e pins it. */
const struct sis_bpage board_bpage[2] = {
    /* Page 0: option bit 3 set, so the bases unshifted. */
    {.f6 = (uint16_t *)0xA02000u,
     .fa = (uint16_t *)0xA02080u,
     .fe = (uint16_t *)0xA02100u,
     .ix = (int16_t *)0xA02180u,
     .ib = (int16_t *)0xA0217Eu},
    /* Page 1: bit 3 clear, every base $200 on. */
    {.f6 = (uint16_t *)0xA02200u,
     .fa = (uint16_t *)0xA02280u,
     .fe = (uint16_t *)0xA02300u,
     .ix = (int16_t *)0xA02380u,
     .ib = (int16_t *)0xA0237Eu}
};

/* $1B12A's nine tables - the routine $28CA6 runs over every record,
 * ported as sis_extents. A static sweep of $1B12A through $1B5A6
 * finds exactly nine absolute operands and the struct has exactly
 * nine fields, which is the cleanest match in this file.
 *
 * The seven ROM tables are pointer tables, and these are their
 * ADDRESSES: sis_extents reads an entry through SIS_AT and chases it
 * the same way, so one spelling serves the board and a host fixture.
 * It held native pointers once, which cost the host every chased path
 * - four bytes in the image cannot carry a 64-bit address - and that
 * is what the second port of $1B12A existed to work around.
 *
 * THE TWO RAM BASES BOTH CARRY A DISPLACEMENT THE NAME HIDES, the
 * same trap t1658 set. The sweep reports $401650 and $40098C, but
 * $1B272 shifts the index left four and then reads `%a1@(4)`, so
 * w1658 is four past that base at $401654 - and our C reading
 * `w1658 + 2 + i` lands on $401656. Those are board_spawn's r14
 * and r16 exactly, which is its "read at +4 and +6" note arriving
 * from a second direction. $1B2C8's own read is `%a1@` with no
 * displacement, so w098c is the base unmodified. */
/* Not static: board_117b2 in board.c wants it too, the same way
 * board_btables and board_bpage are already exported. */

/* $28CA6, the display-list builder's wrapper, now that every field
 * it wants is settled. It zeroes all 31 records, runs $1B12A over
 * each, terminates every queue byte, builds twice and waits a
 * frame.
 *
 * `queue` and `list` ARE ONE TABLE. $28CB0 walks $4003BC writing
 * terminators and $26F58 loads the same address to read them, so
 * the wrapper's queue and the builder's list name the same 32
 * bytes - the shape $40098C already has with three readers.
 *
 * NOT ATTACHED YET. Its consumer is $11428's clear, which also
 * wants a text-layer base that $28C7E takes through bios_tpoke
 * rather than as a cartridge constant. Exported so the finished
 * context is in the build rather than waiting on that. */
const struct sis_28ca6 board_olist = {
    .recs = SIS_OLIST_ADDR,   /* 31 records, stride 14 */
    .queue = SIS_DLIST_ADDR,  /* one terminator byte each */
    .f3f0 = SIS_HEARTBEAT_ADDR,   /* bumped before each build */
    .f39a = 0x40039Au,   /* raised before the wait */
    .pages = board_bpage,
    .list = (uint8_t *)0x4003BCu,   /* the queue again */
    .count = (uint16_t *)0x400406u, /* the emitter's word */
    .opt_ae = 0x4003AEu,
    .tick = (volatile uint8_t *)0x400016u,
    .counter = (volatile uint8_t *)0x4003F0u
};

/* ================= was boardsight.c =================
 *
 * Sisyphus board wiring: the one sight table.
 * The $19E42/$264AA-kind-3 sight tables, which three contexts read
 * and none of them owns: board_rsp.c wires two $19E42 contexts and
 * one $150D0, and rom3.c needs the same twenty addresses again for
 * $14966's closure.
 * THIS USED TO BE A MACRO, and the macro was the wrong shape for
 * what these are. They are constants, so the thing to share is an
 * OBJECT; BOARD_SIGHT instead shared the TEXT and expanded it into
 * each context, which wrote the twenty addresses three times over
 * and put three copies of an identical table in the board image.
 * Writing one address in three places is the disease memmap.py's
 * header describes, and a macro does not cure it - it automates it.
 * IT IS ITS OWN TRANSLATION UNIT so both images can link it. ROM3
 * does not carry board_rsp.c and must not: that file holds every
 * board const, and the window has no room for them. A file with
 * one object in it goes in either image for the cost of the object.
 */

const struct sis_sight sis_board_sight = {
    /* `.mem` IS GONE: sis_sight reaches every address through SIS_AT,
     * the way $264AA's own immediates do. */
    .rowdir = SIS_SIGHT_ROWDIR,
    .steps = SIS_SIGHT_STEPS,
    .cornermask = SIS_SIGHT_CORNERMASK,
    .shape = SIS_SIGHT_SHAPE,
    .rise = SIS_SIGHT_RISE
    /* `.eabf` AND `.eac4` WERE NOT ROM ADDRESSES. $26666 loads $1EABA
     * once and the ROM adds 5 or $A to the pointer; the port folded
     * both displacements in and gave each result a name, which is how
     * one table came to look like three. `.ea6a` went too, on its own
     * note: "never read by the port".
     *
     * SIXTEEN VALUES HAVE NOW COME OFF THIS INITIALIZER and four of
     * them were a bug the file had already described and not believed.
     *
     * EIGHT WENT WITH sis_height, the second port of $177F8 this file
     * was wiring: hed0a, heb3a, hed36, hed62, h417e, h4182, h4176 and
     * s98a. sis_177f8 reads $1ED0A, $1EB3A, $1ED36, $1ED62, $2417E,
     * $24176 and sis_probebias out of the map itself.
     *
     * FIVE MORE WENT WITH sis_walk - tiles, terrain, chain, wbase and
     * sums.
     *
     * AND FOUR WERE RAM CELLS THE ROM READS LIVE, each wired to 0 here
     * because its writer was declined:
     *
     *   .scroll  "UNCONFIRMED: ROM subtracts w($40097E); unread here"
     *   .opt394  "STILL THE WRONG SHAPE... a live read is what the ROM
     *            does... harmless today only because the sight
     *            interiors are declined on this board"
     *   .lvl     "($400474) in the reachable set; writers are declined"
     *   .var45c  "no reachable writer. Revisit on widen."
     *
     * Every one of those notes was right about the ROM and wrong to
     * ship a zero beside it. The interiors stopped being declined when
     * $14C46 was substituted - it reaches sis_sight through $150D0 -
     * and `.scroll = 0` is what made the Marble Munchers vanish from
     * attract: see src/phys.c for the instruction behind each. A field
     * that documents the cell it is standing in for is a field that
     * should be reading it. */
};

/* ================= was boardrespawn.c =================
 *
 * Sisyphus board wiring: the one respawn table.
 * The $19BAA ground context, which two images need and which used to
 * be written twice: board_rsp.c embedded all 49 fields inside
 * board_19baa, and rom3.c carried a second copy for rom3_1cc62 with
 * 21 of them set. Where they overlapped they AGREED - checked field by
 * field - so this is a drift hazard rather than a bug found, and the
 * cure for one address in two files is one object.
 * SIZE-NEUTRAL, which is worth recording because it looked like it
 * would not be. The "21-field subset" was the whole 528-byte struct
 * with 28 members left zero, not a smaller object, so sharing costs
 * the ROM3 window nothing. Those 28 become real addresses there for
 * the first time; a zero field READ as an address would have faulted
 * and nothing faults, so none of them is on rom3_1cc62's path and
 * filling them is inert.
 * ITS OWN TRANSLATION UNIT for boardsight.c's reason: ROM3 cannot
 * carry board_rsp.c, which holds every board const, and a file with
 * one object in it goes in either image for the cost of the object.
 */

/* THE FOUR DIRECTION GROUPS AT $401C28, from $1C676's own shape.
 *
 * $1C676 reads all sixteen words and handles them as four groups of
 * four, each group yielding one direction code into the support
 * dir0 through dir3 ($40066C to $400672) and one height into $400674
 * through $40067A. Within a group it compares a PIVOT word against the
 * other three, and the pivot ROTATES: group 0's sits at +$0, group 1's
 * at +$2, group 2's at +$4, group 3's at +$6. That rotation is why the
 * four fields below land at different offsets in their groups, and it
 * is also why these are four cells rather than an array: a rotating
 * pivot means the code treats each group differently, which is four
 * named objects in the source and not blk[i]. $1C68C through $1C69E
 * load all four bases as flat literals, one per address register, and
 * an array would have produced one base and an index.
 *
 * $1CC62 uses exactly these four of the sixteen, one per group, as the
 * corners it interpolates between: it takes two differences, scales
 * them by sub_x and sub_y, and returns a 16.16 height with .c42's word
 * as the whole part.
 *
 * Plain sums below because tools/wirecheck.py returns None on any
 * initializer holding a '(', and a field it cannot parse is skipped
 * rather than checked. */
/* Cell c then word w: the address is base + Cc + Ww, so each wire
 * below reads as grid[c][w] of the 2x2 neighborhood.
 *
 * NO SIS_CT_ASSERTs ON THESE, deliberately. A line comparing SIS_HB_C1
 * against `4 * sizeof(uint16_t)` restates the #define eight lines up
 * and cannot fail; four of them stood here and proved nothing. The two
 * checks that do have content already run: wirecheck proves each wire
 * below against the ROM's own literal at $1CC62, and the map's abut
 * check proves the $20 span, because $401C28 plus $20 has to land on
 * sis_snd_latch at $401C48 exactly. */
#define SIS_HB_C0 0x00u
#define SIS_HB_C1 0x08u
#define SIS_HB_C2 0x10u
#define SIS_HB_C3 0x18u
#define SIS_HB_W0 0x0u
#define SIS_HB_W1 0x2u
#define SIS_HB_W2 0x4u
#define SIS_HB_W3 0x6u

const struct sis_respawn sis_board_respawn = {
    .anim0 = 0x20FDEu, /* $25FCA diff_25fc2 */
    .scr_fd2 = 0x20FD2u, /* $25BFA/$260B6 diff_25fc2 */
    .scr_faa = 0x20FAAu, /* diff_25c74 ($25DA2) */
    .scr_fb6 = 0x20FB6u, /* $260A0 diff_25fc2 */
    .scr_15f = 0x215F6u, /* $26050 diff_25fc2 */
    .base0 = SIS_SLOTS_ADDR, /* $25FD0 player slot base */
    .dis = SIS_SND_DISABLE_ADDR, /* $158B0 */
    .latch = SIS_SND_LATCH_ADDR, /* stand-in; see a40 above */
    .g462 = SIS_RESPAWN_X_ADDR, /* $25928 diff_2591a */
    .g466 = SIS_RESPAWN_Y_ADDR, /* $25936 */
    .g472 = SIS_RESPAWN_ATTR_ADDR, /* $25966 move byte */
    /* `.disp` STOOD HERE. sis_rbab2 was its last reader and the
     * quantize behind it takes no argument at all, so there is no
     * block base for a board to supply. */
    .g690 = SIS_PUB_X_ADDR, /* $1B9D8 A3 */
    .g692 = SIS_PUB_Y_ADDR, /* $1BA34 */
    .g694 = SIS_NORM_ADDR, /* $1BADE third publish word */
    .g696 = SIS_TILE_X_ADDR, /* $1B9EA */
    .g698 = SIS_TILE_Y_ADDR, /* $1B9E4 */
    .h97e = SIS_H97E_ADDR, /* $1BA40 */
    .state = SIS_LEVEL_ADDR, /* $262E4 diff_13966 */
    /* TWENTY-NINE FIELDS STOOD HERE AND IN THE THREE GAPS ABOVE, and
     * every one was wired to a map constant no routine ever read back.
     * They are named in respawn.h, which also records how the field
     * list partitions by reader. This is the `.disp` and `.kill`
     * removals above, done for the rest of the bag at once: the ground
     * query, the extent rebuild, the proximity scan and the windrose
     * all reach their tables absolutely now, so a board has nothing to
     * supply them. The nine SIS_HB_* and support-block heightgrid and
     * display offsets the four `.c*` and three `.g6a*` fields used are
     * still checked by the map's own abut assertions, which is where
     * that checking belonged. */
    .nslots = SIS_NSLOTS_ADDR, /* $17DAE count word */
    /* `.kill` STOOD HERE WITH SEVEN WIRED ADDRESSES and is gone, one
     * field at a time rather than all at once. `.clear` and `.grant`
     * went first, as arguments. `.q`, `.t1`, `.accflag`, `.t2` and
     * `.t3` went with their callees, once sis_unqueue and sis_award
     * reached their own immediates. `.cnt` and `.base` - $400396 and
     * $400018 - were the last pair, and $15BD0 holds both as
     * instruction literals, so the wiring was transcribing what the
     * routine already knew. */
    .req = {.state = 0x400394u, /* $1397C diff_13966 */
            .flags = 0x40076Au, /* $1396E once-flags */
            .timer = 0x400768u, /* $13A0C entry timer */
            .rec = SIS_DRIVEREC_ADDR, /* $13A1C 25 stride-$56 */
            .rstab = SIS_RINGOFFS_ADDR + 0x10u, /* $13A6E class sound table */
            .scr0b = 0x1D766u, /* $13A48 flavor $0B */
            .scr0d = 0x1D7ACu, /* $13A58 flavor $0D */
            .script = {.rom0 = 0x20C14u, /* $12954 anim base */
                       .dis = SIS_SND_DISABLE_ADDR,
                       .latch = SIS_SND_LATCH_ADDR,
                       .cnt75c = SIS_RECCOUNT_ADDR, /* $129D6 flavor-6 */
                       .clr75e = SIS_RAM_75E_ADDR, /* $129D0 */
                       .base = SIS_SLOTS_ADDR, /* $12AE6 */
                       .nslots = SIS_NSLOTS_ADDR, /* $12B4C */
                       .stab = 0x1EF5Au, /* $12D1C opcode $12 */
                       .w44a = SIS_DRIVE_CURSORS_ADDR, /* $129F0 flavor-3 */
                       .w456 = SIS_DRIVE_COUNTS_ADDR, /* $129FA */
                       .w44e = SIS_DRIVE_CURSORS_ADDR + 0x4u, /* $12A02 */
                       .w458 = SIS_DRIVE_COUNTS_ADDR + 0x2u, /* $12A0C */
                       .w452 = SIS_DRIVE_CURSORS_ADDR + 0x8u, /* $12A14 */
                       .w45a = SIS_DRIVE_COUNTS_ADDR + 0x4u, /* $12A1E */
                       /* .pub HELD NINE ADDRESSES AND IS GONE. Every
                        * one was a fact about the board, which is why
                        * board.h's BOARD_PUBREQ carried the same nine
                        * in a different spelling; src/slots.c names
                        * them itself now and sis_pubreq takes only a
                        * slot. */
                       },
                       /* .rec named the same four cells as
                        * literals - $400974 at $12F7E, $40075C at
                        * $12FA4, $4003BC at $18F52 and $1F0E2 at
                        * $18F70. sis_recctl reads them out of the
                        * map now. */
            .sp3 = {.lvl = 0x400394u, /* $186BE gates on 3 */
                    .slots = SIS_SLOTS_ADDR, /* $186C8 */
                    .nslots = SIS_NSLOTS_ADDR, /* $18700 */
                    .t6 = SIS_LVL3_SEL0_ADDR, /* $1872C */
                    .t7 = SIS_LVL3_WORD2_ADDR, /* $18748 */
                    .t8 = SIS_LVL3_BYTE4_ADDR, /* $1876E */
                    .t9 = SIS_LVL3_BYTE5_ADDR, /* $1877E */
                    .t11 = SIS_LVL3_WORD6_ADDR, /* $18798 */
                    .t9b = SIS_LVL3_SEL1_ADDR, /* $187B8 */
                    .rec = SIS_ROWREC_ADDR, /* $18714/$187D0 36x$10 */
                    .q = SIS_DLIST_ADDR, /* $18F52 */
                    .t1 = SIS_IDMAP_ADDR, /* $18F70 */
                    /* `.disp` went with sis_pubrec's argument. */
                    .go = SIS_RAM_760_ADDR, /* $186B0 */
                    .go64 = SIS_RAM_764_ADDR, /* $186B6 */
                    .rng = 0x4003A6u}}, /* $13AA2 */
};
