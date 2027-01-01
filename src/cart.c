/* cart.c - the cartridge's own entry points.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See cart.h for why this is not in ROM3_SRCS.
 */
#include "cart.h"

#include "attract.h"  /* sis_main_loop, the port of $117B2 */
#include "boot.h"     /* sis_boot_screen, the port of $100E0 */
#include "memmap.h"
#include "pace.h"     /* sis_vblank_isr, the port of $10116 */

/* THE BIOS INPUT SELF TEST'S THREE LABELS, as C strings. See cart.h.
 * They are HERE and not in a romdata.py header because the bytes are
 * all there is to them: a string literal in the translation unit that
 * needs it is what Atari's source had, and generating three arrays of
 * characters from the image would restate the same text without
 * checking anything about it. The run they came from no longer has to
 * carry them. */
const char sis_str_player_1_start[] = "PLAYER 1 START";
const char sis_str_player_2_start[] = "PLAYER 2 START";
const char sis_str_trakball[] = "TRAKBALL";

volatile uint32_t vblank_count = 0;
volatile unsigned char tick_flag = 0;
volatile unsigned short trap_marker = 0;

void sis_board_entry(uint32_t sp, uint32_t code)
{
    /* Written through direct volatile casts rather than the membus
     * accessors. On this target each of these IS the single
     * instruction the ROM uses - a uint16_t store is a move.w and a
     * uint32_t store a move.l, both big-endian by the CPU - and going
     * through the accessors would index a base this translation unit
     * can see is a literal, which cppcheck is right to object to. */

    /* THE CODE IS THE CALLER'S, because there are two ways in and the
     * byte is the only thing that tells them apart. $100A8 stores -1
     * for the ordinary boot and $100D8 stores whatever D0 held for a
     * fault, and both fall into this same tail at $100B0; crt0.S's
     * _reset and _faultgate are those two entries. Atari writes the
     * cell twice, once per entry, which is the same single
     * instruction either way - here it is one store and two callers,
     * because a C function cannot be entered in the middle. */
    *(volatile uint8_t *)SIS_FAULTCODE_ADDR = (uint8_t)code;
    *(volatile uint32_t *)SIS_STACKFLOOR_ADDR = sp;
    *(volatile uint16_t *)SIS_HW_840000_ADDR = 0;
    *(volatile uint16_t *)SIS_RAM_3B6_ADDR = 0xFFFFu;
    *(volatile uint16_t *)SIS_PAGEWORD_LIVE_ADDR = 0x80u;

    /* $100E0, which arms $4003B8 at 300 - the drain gate $1464A reads
     * partway through the cold boot. */
    sis_boot_screen();
}

void sis_board_vblank(void)
{
    /* $10116. On the real board this is the whole VBLANK handler; here
     * crt0.S has already done the counting, the tick, the watchdog and
     * the latch ack, because an interrupt handler's register discipline
     * belongs on the assembly side. What is left is the body.
     *
     * IT HAS TO RUN HERE AND NOT IN main's LOOP: this is what clears
     * the $4003B8 the cold boot's drain gate reads, and main is parked
     * inside that boot's sixty-frame wait while it matters.
     *
     * THE BODY AND NOT THE HANDLER. sis_vblank_isr carries
     * `interrupt_handler`, so it ends in `rte`; calling it from here
     * is a `jmp` to an `rte` with crt0.S's `jsr` return address on the
     * stack, which sent the PC to $01540000. See src/pace.c. */
    sis_vblank_body();
}

int main(void)
{
    /* $117B2 IS the top level, prologue and endless frame loop both,
     * so there is no loop to write here - sis_main_loop runs
     * sis_main_boot once and then sis_main_frame for ever.
     *
     * NO WATCHDOG PET IN THIS FUNCTION. The old entry petted it in its
     * own loop, which was needed when the loop was ours; the pet now
     * lives in crt0.S's VBLANK handler, which is the only place that
     * runs while a frame wait is parked. A pet here would also be a
     * plain store inside a path that never returns, which gcc is
     * entitled to delete. */
    sis_main_loop();
    return 0;
}
