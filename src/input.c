/* $2893C, the switch fold.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "input.h"

#include "membus.h"  /* at_b_live, the one read a compiler must not fold */
#include "memmap.h"  /* SIS_INPORT_ADDR, the board-fixed switch port */
#include "recmap.h"  /* the typed cell: sis_inputdbnc */

#ifndef __m68k__
uint8_t sis_switch_in;
unsigned sis_switch_reads;
#endif

/* THE PORT, READ ONCE. On the cartridge this is at_b_live and not
 * at_b, for the same reason $28DEA's tick read is: the value comes
 * from outside the program, so the load is one a compiler must not
 * lift, fold or repeat. On a host SIS_AT would index sixteen megabytes
 * into the fixture image, so the host side answers from a variable
 * instead and counts the call. */
static uint8_t sis_switch_port(void)
{
#ifdef __m68k__
    return at_b_live(SIS_INPORT_ADDR);
#else
    sis_switch_reads++;
    return sis_switch_in;
#endif
}

/* $2893C, tagged for tools/audit.py (FUN_0002893c).
 *
 * A TWO-SAMPLE DEBOUNCE AND A FALLING-EDGE LATCH, in that order.
 *
 * THE STATE RULE IS TWO READ-MODIFY-WRITES AND NOT ONE EXPRESSION.
 * $28956 is `or.b D0,(A0)` with D0 holding `prev & in`, and $2895C is
 * `and.b D0,(A0)` with D0 holding `prev | in`. So a bit is SET when
 * the last two samples both read it high and CLEARED when they both
 * read it low, and left alone when they disagree: the state only
 * follows a line that has held still for two samples, which is what a
 * debounce is. Written as two statements because the two rules are
 * what the routine is and a fused expression hides them, NOT to
 * reproduce the two writes: GCC computes the whole state in D0 and
 * stores it once, so our image never shows the intermediate value the
 * ROM's `or.b` leaves in the cell. Nothing here reads that cell with
 * interrupts enabled, so the difference is not observable; if a
 * handler ever does, this is the line that has to change.
 *
 * THE EDGE MASK IS OR-ACCUMULATED AND NEVER CLEARED HERE. $28968 is
 * `or.b D0,($4003AC).l`, so this routine only ever adds bits; whoever
 * consumes them is what clears the cell. The bits it adds are
 * `old & (old ^ new)`, which is set exactly where a bit WAS high and
 * is now low, so the latch records releases and not presses.
 *
 * THE OLD STATE IS SAVED BEFORE THE FOLD, at $28950 into D2, which is
 * also the one register the routine bothers to preserve across the
 * call. Reading the state again after the fold would compare the new
 * value with itself and latch nothing, for every input.
 *
 * COST: 203 cycles against the ROM's 183, 1.10x, measured by the
 * cycles_planted row. The gap is addressing and not arithmetic. The
 * ROM loads $4003A8 and $4003AA into A0 and A1 once and reaches the
 * cells through `(An)`; GCC emits an absolute long for all seven
 * accesses and spills a byte through A0 with `moveaw`/`movew` on top
 * of that. THREE C SHAPES WERE MEASURED AND ALL THREE GAVE 203: this
 * one, one caching the previous sample in a local, and one reaching
 * the cells through a `struct sis_dbnc *const`. GCC folds the pointer
 * back to absolutes, so the C has no say here and the plainest form
 * is the one to keep.
 */
void sis_switch_sample(void)
{
    const uint8_t in = sis_switch_port();
    const uint8_t was = sis_inputdbnc.state;

    sis_inputdbnc.state |= (uint8_t)(sis_inputdbnc.prev & in);
    sis_inputdbnc.state &= (uint8_t)(sis_inputdbnc.prev | in);
    sis_inputdbnc.prev = in;
    sis_inputdbnc.edges |= (uint8_t)(was & (was ^ sis_inputdbnc.state));
}
