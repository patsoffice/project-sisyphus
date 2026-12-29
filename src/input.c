/* $2893C, the switch fold.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "input.h"

#include "membus.h"  /* at_b_live, the one read a compiler must not fold */
#include "memmap.h"  /* SIS_INPORT_ADDR, the board-fixed switch port */
#include "recmap.h"  /* the typed cell: sis_inputdbnc */
#include "sysctl.h"  /* sis_halt, sis_irq_mask, sis_watchdog_pet */
#include "romcall.h" /* sis_rom_28d02 */
#include "players.h" /* sis_slots and its timer */
#include "biosabi.h"
#include "display_tiles.h" /* BIOS_THUNK_472A, the $1CC start */

#ifndef __m68k__
uint8_t sis_switch_in;
unsigned sis_switch_reads;
int32_t sis_start_answer;
unsigned sis_start_asks;
uint8_t sis_start_arg;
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

/* THE BIOS START CALL, the same shape sis_switch_port has and for the
 * same reason. $289A2 is `pea (1).w; jsr $1CC`, which only exists on
 * a cartridge; the host side answers from a variable so a test can
 * drive BOTH the acceptance and the refusal. A host side that always
 * answered zero would make the refusal arm unfalsifiable, which is
 * the trap src/bios.h warns about for bios_perform generally. */
static int32_t sis_start_game(int32_t n)
{
#ifdef __m68k__
    const uint32_t args[1] = { (uint32_t)n };

    return (int32_t)bios_perform(BIOS_THUNK_472A, 1u, args);
#else
    sis_start_asks++;
    sis_start_arg = (uint8_t)n;
    return sis_start_answer;
#endif
}

/* $28972, tagged for tools/audit.py (FUN_00028972).
 *
 * THE START BUTTONS AND THE SERVICE SWITCH, the ninth of $28788's
 * per-frame calls. It samples the switches, answers a start press,
 * then does whatever the service switch is asking for.
 *
 * EVERY BIT OF SIS_INPORT IS ACTIVE LOW, so a SET bit in the
 * debounced state means that button is RELEASED and the tests below
 * read inverted from how they look.
 *
 * A START PRESS ONLY COUNTS IN STATE 1, and the ORDER inside that
 * arm is what a port gets wrong: $2899A clears the edge bit BEFORE
 * asking the BIOS, so a refused press is still consumed, while a
 * press arriving in the wrong state is not cleared at all and is
 * still there on a later frame.
 *
 * THE SERVICE SWITCH HAS TWO ANSWERS AND THEY DIFFER BY ONE WRITE.
 * Held with both start buttons released it reaches sis_halt, which
 * masks and spins WITHOUT petting the watchdog, so the board resets
 * and comes up in its self test: that is the mechanism, not a hang.
 * Held with a start button down it freezes instead, petting the
 * watchdog every pass until service is let go.
 *
 * THE FREEZE PAYS THE TIME BACK. Every slot that is alive and not in
 * state 2 gains 60 seconds, capped at 360, so a game frozen for a
 * service call is not also a game lost.
 *
 * BOTH SERVICE READS GO THROUGH sis_switch_port, which is at_b_live
 * on the cartridge. A plain at_b would let the compiler test once
 * and branch for ever, which is precisely the loop sis_halt wants
 * and the exact opposite of this one. It also has to be that
 * function and not at_b_live written out here: on a host SIS_AT
 * would index sixteen megabytes into the fixture image, and going
 * through the seam is what lets tests/test_input.c release service
 * from inside the loop. */
void sis_service_poll(void)
{
    uint8_t i;

    sis_switch_sample();

    if ((sis_inputdbnc.edges & 1u) != 0u && sis_master == 1) {
        sis_inputdbnc.edges &= (uint8_t)~1u;
        if (sis_start_game(1) != 0) {
            sis_nslots = 1u;
            sis_master = 5;
        }
    }

    if ((sis_inputdbnc.edges & 2u) != 0u && sis_master == 1) {
        sis_inputdbnc.edges &= (uint8_t)~2u;
        if (sis_start_game(2) != 0) {
            sis_nslots = 2u;
            sis_master = 5;
        }
    }

    if ((sis_switch_port() & 0x40u) != 0u) {
        return;
    }

    if ((sis_inputdbnc.state & 1u) != 0u
        && (sis_inputdbnc.state & 2u) != 0u) {
        sis_halt();
        return;
    }

    if ((sis_inputdbnc.state & 1u) == 0u) {
        sis_seam_stash(1);
    }

    sis_irq_mask();

    while ((sis_switch_port() & 0x40u) == 0u) {
        sis_watchdog_pet();
    }

    sis_irq_unmask();

    for (i = 0; i != 2u; i++) {
        const uint8_t st = sis_slots[i].status;

        if (st != 0u && st != 2u) {
            int16_t secs = (int16_t)(sis_slots[i].timer.secs + 0x3C);

            if (secs > 0x168) {
                secs = 0x168;
            }

            sis_slots[i].timer.secs = secs;
        }
    }

    if ((sis_inputdbnc.state & 1u) == 0u) {
        sis_seam_stash(0);
    }

    sis_ram_3b2[0] = 0x40u;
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
