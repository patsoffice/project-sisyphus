/* The frame pacing: $28DEA, which waits for the next vblank, and
 * $28DB8, which waits for several and watches the state while it does,
 * with the two per-frame sequencers either side of that wait: $10FCE,
 * which the game runs, and $28788, which the interrupt runs.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_PACE_H
#define SISYPHUS_PACE_H

#include <stdint.h>

/* $28DEA. No arguments and no answer: it reaches both of its cells by
 * address. Seventeen call sites, every one of them a bare `jsr`.
 *
 * IT DOES NOT RETURN UNTIL AN INTERRUPT HAS RUN, which is a fact about
 * this entry and not about its C: a caller with interrupts masked
 * never leaves it. That is why no planted-call row exists for it in
 * tests/phosphor, and why one must not be written: check-effects and
 * check-cycles-planted both call with interrupts off, so a row here
 * would hang the gate rather than fail it.
 *
 * check-sub IS A DIFFERENT GATE AND IT DOES COVER THIS. Its rows run
 * on a live machine with interrupts on, and routines.rhai has carried
 * one for $28DEA since before this port: 60 paired calls from frame
 * 305, witnessing the tick ON THE WAY IN and the heartbeat pair after.
 * Its own note records four breaks it catches, the dropped spin among
 * them; those were measured against an earlier port, so this one was
 * re-checked by dropping the heartbeat bump, which failed 60 of 60.
 * The commit that landed this file said there was no phosphor row at
 * all, which was wrong about that gate. */
void sis_frame_wait(void);

/* $10FCE. The game's frame: eleven calls in order with two heartbeat
 * bumps among them. $1101E runs it twice, once per field. */
void sis_frame_drive(void);

/* $28DB8. HOLD FOR N FRAMES, AND GIVE UP IF THE MACHINE CHANGES STATE.
 * Sixteen instructions: save the low byte of sis_master, then call
 * sis_frame_wait up to N times, ending early the first time the saved
 * byte stops matching the whole word.
 *
 * THE COUNT IS A WORD, not the long that is pushed. $28DBC is
 * `move.w (0xe,SP),D0w`, so a caller pushing $00010000 asks for no
 * wait at all.
 *
 * NINETEEN CALL SITES, which is what makes it worth its 50 bytes:
 * fifteen direct and four through the pointer $11664 loads. */
void sis_frame_hold(int32_t frames);

/* $28788. No arguments and no answer. NOTHING IN THE CARTRIDGE CALLS
 * IT: the 68010 takes the vblank vector to this address, so the entry
 * patch is the only path in and there is no call site to rewrite. See
 * the body in pace.c for the order of its nine unconditional calls and
 * its four arms. */
void sis_frame_service(void);

/* $10116. The VBLANK handler that calls the service above. Declared so
 * rom3.c can name it; nothing in the port calls it, the board's own
 * vector pointer at $10006 being its only entry. */
/* The handler, for ROM3's substitution of $10116, and its body, for
 * the whole-program cartridge, which arrives through crt0.S's vector
 * with the registers already saved. Calling the handler from C puts an
 * `rte` on a `jsr` frame. */
void sis_vblank_body(void);
void sis_vblank_isr(void);

#endif /* SISYPHUS_PACE_H */
