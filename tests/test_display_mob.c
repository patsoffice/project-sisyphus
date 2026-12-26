/* $28CA6, on the host: the reset both display lists get between scenes.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY THIS ROUTINE IS CHECKED HERE AND NOT ON THE BOARD. $28CA6 ends on
 * sis_frame_wait, which clears the tick and spins until the VBLANK
 * handler sets it. Both snapshot gates plant the call with every
 * interrupt masked and run until a fake return address is reached, so
 * the spin never releases and the sentinel never arrives; unmasking to
 * let the handler run faults instead, because a planted machine was
 * never booted. The one board gate needing no return is ab_sub, which
 * pairs calls across two free-running machines, and docs/ab-ram.md
 * records $28CA6 entering TWICE in a window where its neighbors $117B2
 * and $28788 enter 707 and 712 times. A row reports the median of
 * twelve paired calls, so two cannot make one.
 *
 * That left the routine with no check of any kind, which is why the
 * asymmetry its own port comment calls the one count worth stating
 * twice is stated here: sis_olist has 31 records and sis_dlist has 32
 * bytes, both walks share one counter, and THE LAST BYTE IS NEVER
 * WRITTEN. Staging that byte with a value the routine never writes is
 * what turns "Atari's asymmetry" into something a port can fail.
 *
 * THE STAGED KIND IS $2C AND NOT ZERO, deliberately. $1B12A's kind-0
 * arm pushes a free entry to $7FFF on all three axes and its kind-$2C
 * arm puts a point at the ORIGIN, so the two arms are distinguishable
 * in the record afterwards. The routine frees the slot and then boxes
 * it, in that order; a port that boxed first would read $2C and leave
 * zeros where this file requires $7FFF.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "display_list.h"
#include "display_mob.h"
#include "memmap.h"
#include "mobrec.h"
#include "pace.h"
#include "recmap.h"
#include "romcall.h"

/* THE TWO CALLS $28CA6 MAKES THAT THIS FILE STANDS IN FOR, counted
 * rather than run. $26F3E is the display-list builder, ours now as
 * sis_display_build, and the frame wait is a spin on hardware; what
 * this file can check is that each was entered, how often, and WITH
 * WHAT ALREADY DONE. The board oracle is what checks the routines
 * themselves, and diff_26f3e.rhai the builder. */
static int n_26f3e;
static uint8_t hb_at_26f3e[2];
static int n_wait;
static uint8_t latch_at_wait;

void sis_display_build(void)
{
    /* The heartbeat AS THE DRIVER SEES IT. $28CA6 bumps it before each
     * of the two calls, so these two samples separate that from two
     * bumps followed by two calls, which the port comment warns is not
     * what the ROM does and which every other assertion here would
     * accept. */
    if (n_26f3e < 2) {
        hb_at_26f3e[n_26f3e] = sis_heartbeat[0];
    }
    n_26f3e++;
}

void sis_frame_wait(void)
{
    /* The latch ON THE WAY IN: $28CEE asks for the latch and $28CF6
     * hands off, in that order. Sampling it here is the only way to see
     * the order from outside, since both are still set when the routine
     * returns. */
    latch_at_wait = sis_frame_latch;
    n_wait++;
}

#define STAGED_KIND 0x2Cu
#define STAGED_WORD 0x1234
#define STAGED_BYTE 0x5Au
#define DEADMAN 0x77u

int main(void)
{
    int i;

    /* THE LOOP BOUND IS A FACT AND NOT A CONVENIENCE. $28CD0 loads $1F
     * and $28CD4 branches while the counter differs, so the body runs
     * for 0 through 30; recmap.h derives the same 31 from $1B2 over $E.
     * Asserting it here means a map change that widened the array would
     * fail this file rather than silently change what the loops below
     * cover. */
    assert(SIS_OLIST_COUNT == 31);
    assert(sizeof sis_dlist == 32);

    for (i = 0; i < SIS_OLIST_COUNT; i++) {
        sis_olist[i].kind = STAGED_KIND;
        sis_olist[i].index = (uint8_t)i;
        sis_olist[i].lo[0] = STAGED_WORD;
        sis_olist[i].lo[1] = STAGED_WORD;
        sis_olist[i].lo[2] = STAGED_WORD;
        sis_olist[i].hi[0] = STAGED_WORD;
        sis_olist[i].hi[1] = STAGED_WORD;
        sis_olist[i].hi[2] = STAGED_WORD;
    }
    memset(sis_dlist, STAGED_BYTE, sizeof sis_dlist);
    sis_heartbeat[0] = 0;
    sis_heartbeat[2] = DEADMAN;
    sis_frame_latch = 0;

    sis_mob_reset();

    /* ---- A: the two walks, and the byte the shorter one leaves ------ */
    {
        for (i = 0; i < SIS_OLIST_COUNT; i++) {
            /* A1: every slot is free. Kind zero IS free, as the struct's
             * own note says, so this is the whole of the first store. */
            assert(sis_olist[i].kind == 0);

            /* A2: and its list byte carries the terminator. */
            assert(sis_dlist[i] == 0xFFu);
        }

        /* A3: THE THIRTY-SECOND BYTE IS NOT WRITTEN. This is the count
         * the port comment states twice: the two walks share one
         * counter, the object array ends first, and sis_dlist's last
         * byte keeps whatever was there. A port that ran the loop to 32
         * would terminate this byte too AND box a thirty-second object
         * one past the end of the array. */
        assert(sis_dlist[31] == STAGED_BYTE);
    }

    /* ---- B: the order within one pass ------------------------------- */
    {
        for (i = 0; i < SIS_OLIST_COUNT; i++) {
            /* B1: THE BOX IS THE FREE ENTRY'S, which says the slot was
             * freed BEFORE it was boxed. $1B13A loads $7FFF into all
             * three lows with a zero extent, and the tail writes lo and
             * then lo + extent, so both corners read $7FFF. Had the port
             * boxed first, $1B12A would have seen the staged kind $2C
             * and left a point at the origin instead.
             *
             * SLOT 0 IS WHY THE LOOP STARTS AT ZERO AND IS NOT CHECKED
             * TWICE. $28CBA saves the pointer, $28CBE advances the
             * register and $28CC0 pushes the SAVED copy, so a port that
             * handed over the advanced pointer would box slot i+1 each
             * pass and leave slot 0 with the staged word. This group
             * catches that at i == 0; a second assertion naming slot 0
             * was here and was DELETED, because `lo[0] != STAGED_WORD`
             * cannot fail unless the line above it already has. */
            assert(sis_olist[i].lo[0] == 0x7FFF);
            assert(sis_olist[i].lo[1] == 0x7FFF);
            assert(sis_olist[i].lo[2] == 0x7FFF);
            assert(sis_olist[i].hi[0] == 0x7FFF);
            assert(sis_olist[i].hi[1] == 0x7FFF);
            assert(sis_olist[i].hi[2] == 0x7FFF);
        }
    }

    /* ---- C: the pacing, and what each call saw ---------------------- */
    {
        /* C1: the driver twice, the wait once. */
        assert(n_26f3e == 2);
        assert(n_wait == 1);

        /* C2: A BUMP BEFORE EACH, not two bumps and then two calls. The
         * counter at sis_heartbeat is what $28788's deadman compares
         * against its copy, rebooting the board after 21 frames without
         * a change, so the pacing is the point of the pair rather than a
         * detail of it. */
        assert(hb_at_26f3e[0] == 1);
        assert(hb_at_26f3e[1] == 2);
        assert(sis_heartbeat[0] == 2);

        /* C3: AND THE DEADMAN'S OWN COPY IS LEFT ALONE. $28788 writes
         * +$2; this routine writes +$0 and nothing else, so a port that
         * bumped both would satisfy every count above while disarming
         * the watchdog it is supposed to feed. */
        assert(sis_heartbeat[2] == DEADMAN);

        /* C4: the latch was asked for BEFORE the hand-off, and is still
         * set afterwards. */
        assert(latch_at_wait == 1);
        assert(sis_frame_latch == 1);
    }

    printf("test_display_mob: ok\n");
    return 0;
}
