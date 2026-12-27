/* blank.c - taking the screen down between scenes.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "blank.h"

#include "display_alpha.h"
#include "display_mob.h"
#include "display_tiles.h"
#include "pace.h"
#include "palette.h"
#include "text.h"

/* $11428, tagged for tools/audit.py (FUN_00011428).
 *
 * THE ORDER IS THE WHOLE ROUTINE. It computes nothing: its only
 * contribution is that the frame wait comes first and the six clears
 * come in this order, so a reordered, missing or extra call is the
 * only break there is to catch. tests/phosphor/diff_11428.rhai steps
 * over each callee and reads the address the jsr pushed, which pins
 * every one of the six to its own instruction.
 *
 * THE FRAME WAIT COMES FIRST so that nothing below it is seen half
 * done. $28DEA clears $400016 and spins until the VBLANK handler sets
 * it, which is also why the differential cannot let it run.
 *
 * ONE PUSHED LONG SERVES TWO CALLS on the board and neither here.
 * $11440's `clr.l -(SP)` is the row argument $28C7E reads, and
 * $1144E pops it only after $28CA6 has also returned, so the zero is
 * still on the stack across the object-list reset. $28CA6 never reads
 * it: it takes no arguments, and the sharing is an artifact of the
 * one addq rather than anything either callee sees. In C the argument
 * belongs to sis_alpha_clear alone.
 *
 * NO ROW IN routines.rhai AND NONE IN oracle_effects.rhai, which is a
 * decision rather than an omission.
 *
 * A cycle row would measure the frame wait. $28DEA spins until the
 * VBLANK handler sets $400016, so most of what either side spends
 * here is time until the next vblank: the median of twelve calls
 * would report the phase the two machines happened to be in and not
 * the cost of any code. A number that moves on its own is worse than
 * no number.
 *
 * An effects row would re-compare the six callees' writes. Each of
 * them has its own row already, and the union of six clears is what
 * those six rows are for; the one thing this routine contributes,
 * the ORDER, is a sequence rather than a final state, and an oracle
 * that compares memory after the call cannot see it. That is what
 * the differential's two legs read instead. */
void sis_screen_blank(void)
{
    sis_frame_wait();
    sis_palette_clear();
    sis_tiles_clear();
    sis_text_init();
    sis_alpha_clear(0);
    sis_mob_reset();
}
