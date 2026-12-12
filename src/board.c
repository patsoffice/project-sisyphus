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
#define B_TOGGLE 0x400394u
#define B_F396 0x400396u
#define B_F39A 0x40039Au
#define B_F39C 0x40039Cu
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
#define B_F3E2 0x4003E2u
#define B_F3E4 0x4003E4u
#define B_F3E6 0x4003E6u
#define B_F3E8 0x4003E8u
#define B_F3EA 0x4003EAu
#define B_F3EE 0x4003EEu
#define B_F3F0 0x4003F0u
#define B_F408 0x400408u
#define B_F40C 0x40040Cu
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
#define B_LVL_SLICE 0x1FC10u
#define B_LVL_TAB 0x20534u
#define B_TAIL_SRC 0x1FBD0u
#define B_DESC0 0x22A1Au
#define B_DESC1 0x228E2u

/* ---- the records the port writes through ---- */

/* These are the only pieces that need work RAM, and sys1.ld puts
 * them above the record block. Nothing drains them yet: the staged
 * blits are never blitted, the sound latch is never handed to the
 * sound driver, and the pending record only says which unported
 * routines were reached. */
volatile uint8_t sis_board_snd_latch;
struct sis_pending sis_board_pending;
static struct bios_blit board_blit;
static struct bios_vmode board_vmode;

/* Three contexts a routine takes by non-const pointer, so they
 * cannot live in ROM even though only their fields are read. */
static struct sis_lvltable board_lvl;
static struct sis_armreset board_arms;
static struct sis_palclear board_pal;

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
    0,                           /* snd_latch, filled at run time */
    B_BIOS_CTL, B_BIOS_REC,
    &sis_board_pending, &board_blit, &board_vmode,
    &board_reg, &board_dereg, &board_ctr,
    &board_lvl, &board_arms, &board_pal,
    &board_desc, &board_boot,
    (volatile uint8_t *)B_TICK, (volatile uint8_t *)B_HEART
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
void sis_board_vblank(void)
{
    sis_10146(SIS_MEM, &board_boot);
}

void sis_board_boot(void)
{
    /* The three non-const contexts, and the one field of the cold
     * context that is not a compile-time constant. */
    board_lvl.mem = SIS_MEM;
    board_lvl.tab_addr = B_LVL_TAB;
    board_lvl.lvl_base = B_LVL_SLICE;
    board_lvl.level = 0;
    board_lvl.tail.mem = SIS_MEM;
    board_lvl.tail.dst_addr = B_PALETTE;
    board_lvl.tail.src_addr = B_TAIL_SRC;

    board_arms.mem = SIS_MEM;
    /* The six arm-record arrays, contiguous and in the order
     * $10392 walks them. */
    board_arms.f0ba = 0x4019F8u;
    board_arms.f096 = 0x401890u;
    board_arms.f07a = 0x401482u;
    board_arms.f006 = 0x401302u;
    board_arms.effe = 0x4009A4u;
    board_arms.f016 = 0x400A9Cu;

    board_pal.mem = SIS_MEM;
    board_pal.base_addr = B_PALETTE;
    /* $0121AC counts $1FF down through a dbf, so 512 longs. */
    board_pal.longs = 512;

    {
        /* The sound latch has no board address: $158AC hands the
         * id to the sound driver through $23C, which the port
         * stages instead. Our own byte stands in until something
         * performs it. */
        struct sis_1464a cold = board_cold;

        cold.snd_latch = (uint32_t)(unsigned long)&sis_board_snd_latch;
        sis_1464a(&cold);
    }
}
