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

#include "input.h"
#include "recmap.h"

/* The rule, written once, so the cases below compare against the two
 * halves rather than against a second copy of the port. */
static uint8_t fold(uint8_t prev, uint8_t state, uint8_t in)
{
    return (uint8_t)((state | (prev & in)) & (prev | in));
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

    printf("test_input: ok\n");
    return 0;
}
