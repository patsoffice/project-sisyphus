/* $2893C, on the host: the one thing the board cannot count.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THE BOARD ROW CANNOT REACH HERE, and it is not an arm of the
 * logic. tests/phosphor/diff_2893c.rhai covers the debounce and the
 * edge latch over 64 vectors, and it covers them better than a host
 * can, because it reads the real port. Two things are invisible to it:
 *
 *   HOW MANY TIMES THE PORT WAS READ. $2894A loads $F60001 into D1
 *   once and every later use is a register read. Nothing in RAM
 *   records that, so a port reading the hardware once per use would
 *   pass every board vector on a still machine and diverge the moment
 *   a switch moves mid-routine, which is the only moment that matters.
 *
 *   A SAMPLE THE BOARD NEVER PRODUCES. The port reads $7F or $6F in
 *   attract and a differential cannot stage it, so $00 and $FF - the
 *   two inputs that collapse one arm of the state rule - are reachable
 *   from a host and nowhere else.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "display_tiles.h"
#include "input.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h" /* the host-half prototypes for the two stubs below */
#include "sysctl.h"

/* The rule, written once, so the cases below compare against the two
 * halves rather than against a second copy of the port. */
static uint8_t fold(uint8_t prev, uint8_t state, uint8_t in)
{
    return (uint8_t)((state | (prev & in)) & (prev | in));
}

/* THE ONE ROM CALL THIS TEST HAS TO STAND IN FOR. $28D02 is a witness
 * and not a bare stub: sis_service_poll calls it with 1 before the
 * freeze and 0 after, and that pair is a property worth asserting
 * rather than discarding.
 *
 * sis_rom_2ff40 STOOD HERE TOO, as a no-op, and is gone: $2FF40 is a
 * port now and src/slapstic.c comes with src/sysctl.c, so the real
 * sis_bank_write_at links instead of a stub that could have let a
 * caller change unnoticed. On the host it is only the arithmetic
 * fallback - the proven fragments are behind __m68k__ - and nothing
 * here reaches it either way. */
static unsigned n_28d02;
static int32_t arg_28d02[4];

void sis_seam_stash(int32_t n)
{
    if (n_28d02 < 4u) {
        arg_28d02[n_28d02] = n;
    }
    ++n_28d02;
}

/* $28972's FREEZE PATH, driven from the host because the board
 * cannot reach it.
 *
 * tests/phosphor/diff_28972.rhai covers the start arms and tells the
 * two service answers apart by the watchdog, which is all a plant can
 * do. The tail is out of its reach: entering the freeze and leaving
 * it takes an input change mid-call, and the unmask that follows lets
 * the VBLANK handler write the very cells the tail writes.
 *
 * MEASURED, NOT ASSUMED. That differential used to plant $28A32, one
 * instruction past the unmask. substitute.py writes six bytes at
 * $28972 and nothing else, so $28A32 still holds Atari's
 * instructions: with sis_service_poll's 60 changed to 7 and its $40
 * to $11, a plant there still answered 160, 260 and 64 - Atari's
 * exact numbers. Eight checks that could not fail. They are here
 * instead.
 *
 * The hook is what makes the loop finite: sysctl.h put it there for
 * this path, and it releases service from inside the spin. */
static unsigned pets_before_release;

static void release_service(void)
{
    if (sis_watchdog_pets >= pets_before_release) {
        sis_switch_in = (uint8_t)(sis_switch_in | 0x40u);
    }
}

/* Stage both slots and hold service down, with p1_start as asked.
 * `live` is the released-everything sample; clearing a bit holds
 * that switch, because every bit of the port is ACTIVE LOW. */
static void freeze(uint8_t st0, int16_t clk0, uint8_t st1, int16_t clk1,
                  int hold_start, unsigned release_after)
{
    const uint8_t live = 0xFFu;
    uint8_t held = (uint8_t)(live & ~0x40u);

    if (hold_start) {
        held = (uint8_t)(held & ~0x01u);
    }

    sis_slots[0].status = st0;
    sis_slots[0].timer.secs = clk0;
    sis_slots[1].status = st1;
    sis_slots[1].timer.secs = clk1;

    sis_inputdbnc.prev = held;
    sis_inputdbnc.state = held;
    sis_inputdbnc.edges = 0;
    sis_master = 9;
    sis_ram_3b2[0] = 0;

    sis_switch_in = held;
    sis_switch_reads = 0;
    n_28d02 = 0;
    sis_watchdog_pets = 0;
    sis_irq_mask_count = 0;
    sis_irq_unmask_count = 0;
    sis_halt_count = 0;
    pets_before_release = release_after;
    sis_watchdog_hook = release_service;

    sis_service_poll();

    sis_watchdog_hook = 0;
}

static void sample(uint8_t prev, uint8_t state, uint8_t edges, uint8_t in)
{
    sis_inputdbnc.prev = prev;
    sis_inputdbnc.state = state;
    sis_inputdbnc.edges = edges;
    sis_inputdbnc.odd_1 = 0x3C;
    sis_inputdbnc.odd_3 = 0x3C;
    sis_inputdbnc.odd_5 = 0x3C;
    sis_switch_in = in;
    sis_switch_reads = 0;
    sis_switch_sample();
}

int main(void)
{
    /* ---- A: the port is read exactly once ------------------------- */
    {
        sample(0x5A, 0xA5, 0x00, 0x3C);

        /* A1: ONE READ, which is the whole reason this file exists.
         * The routine uses the sample four times - twice in the state
         * rule and once each for the store and nothing else - so a
         * count of four would mean every use went back to the port. */
        assert(sis_switch_reads == 1);
    }

    /* ---- B: the two samples that collapse an arm ------------------- */
    {
        /* B1: AN ALL-ZERO SAMPLE CANNOT SET ANY BIT. With in == 0 the
         * or contributes nothing and the and reduces to `prev`, so the
         * state can only lose bits. The board never sees this input. */
        sample(0xFF, 0xA5, 0x00, 0x00);
        assert(sis_inputdbnc.state == fold(0xFF, 0xA5, 0x00));
        assert(sis_inputdbnc.state == 0xA5);

        sample(0x0F, 0xFF, 0x00, 0x00);
        assert(sis_inputdbnc.state == 0x0F);

        /* B2: AN ALL-ONES SAMPLE CANNOT CLEAR ANY BIT, by the mirror
         * argument: the and is over $FF and the or adds `prev`. */
        sample(0xF0, 0x0F, 0x00, 0xFF);
        assert(sis_inputdbnc.state == fold(0xF0, 0x0F, 0xFF));
        assert(sis_inputdbnc.state == 0xFF);
    }

    /* ---- C: the latch accumulates and the store lands -------------- */
    {
        /* C1: a bit that was high and is now low is latched, ON TOP of
         * what the cell already held. */
        sample(0x00, 0xFF, 0x81, 0x00);
        assert(sis_inputdbnc.state == 0x00);
        assert(sis_inputdbnc.edges == 0xFF);

        /* C2: and a bit that was LOW and is now high is not. The latch
         * records releases, not presses, which is the one thing about
         * it a reader has to know. */
        sample(0xFF, 0x00, 0x00, 0xFF);
        assert(sis_inputdbnc.state == 0xFF);
        assert(sis_inputdbnc.edges == 0x00);

        /* C3: the sample is left in the previous-sample byte, which is
         * what the board row reads back to learn the input. */
        sample(0x12, 0x34, 0x00, 0xC3);
        assert(sis_inputdbnc.prev == 0xC3);
    }

    /* ---- D: the odd halves ----------------------------------------- */
    {
        sample(0xFF, 0xFF, 0xFF, 0x00);
        assert(sis_inputdbnc.odd_1 == 0x3C);
        assert(sis_inputdbnc.odd_3 == 0x3C);
        assert(sis_inputdbnc.odd_5 == 0x3C);
    }

    /* ---- E: the service freeze pays the clocks back ---------------- */
    {
        freeze(1, 100, 1, 200, 1, 3);
        assert(sis_slots[0].timer.secs == 160);
        assert(sis_slots[1].timer.secs == 260);
        assert(sis_ram_3b2[0] == 0x40);
        /* It masked before the spin and unmasked after, once each. */
        assert(sis_irq_mask_count == 1);
        assert(sis_irq_unmask_count == 1);
        assert(sis_halt_count == 0);
        /* And it really petted, rather than falling straight through. */
        assert(sis_watchdog_pets >= 3);
        /* $28D02 came once with 1 before the freeze and once with 0
         * after it, which is the whole of the pair. */
        assert(n_28d02 == 2u);
        assert(arg_28d02[0] == 1);
        assert(arg_28d02[1] == 0);
    }

    /* ---- F: a dead slot and a state of 2 are both skipped ---------- */
    {
        freeze(0, 100, 2, 200, 1, 2);
        assert(sis_slots[0].timer.secs == 100);
        assert(sis_slots[1].timer.secs == 200);
    }

    /* ---- G: the cap is 360, and 300 reaches it exactly ------------- */
    {
        freeze(1, 330, 1, 400, 1, 2);
        assert(sis_slots[0].timer.secs == 360);
        assert(sis_slots[1].timer.secs == 360);

        freeze(1, 300, 0, 0, 1, 2);
        assert(sis_slots[0].timer.secs == 360);
    }

    /* ---- H: both starts released is the self test, not the freeze --- */
    {
        freeze(1, 100, 1, 200, 0, 2);
        assert(sis_halt_count == 1);
        /* sis_halt masks for itself, so this path does not. */
        assert(sis_irq_mask_count == 0);
        assert(sis_irq_unmask_count == 0);
        /* It pets nothing: that absence is what resets the board. */
        assert(sis_watchdog_pets == 0);
        /* And it returns before the tail. */
        assert(sis_slots[0].timer.secs == 100);
        assert(sis_ram_3b2[0] == 0);
        /* The self test asks $28D02 for nothing at all. */
        assert(n_28d02 == 0u);
    }

    /* ---- I: service released does none of it ----------------------- */
    {
        sis_slots[0].status = 1;
        sis_slots[0].timer.secs = 100;
        sis_inputdbnc.prev = 0xFF;
        sis_inputdbnc.state = 0xFF;
        sis_inputdbnc.edges = 0;
        sis_ram_3b2[0] = 0;
        sis_switch_in = 0xFF;
        sis_watchdog_pets = 0;
        sis_halt_count = 0;
        sis_irq_mask_count = 0;
        sis_service_poll();
        assert(sis_halt_count == 0);
        assert(sis_watchdog_pets == 0);
        assert(sis_irq_mask_count == 0);
        assert(sis_slots[0].timer.secs == 100);
        assert(sis_ram_3b2[0] == 0);
    }

    printf("test_input: ok\n");
    return 0;
}
