/* Shims that let the genuine ROM call our ports.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Built into the ROM3 window at $30000 by rom3.ld, never into the
 * cartridge image. A patched call site in the Atari ROM reaches one
 * of these instead of its own routine, so the real game drives our
 * code with its real inputs in its real order - see rom3.ld for why
 * that is worth having.
 *
 * NO ASSEMBLY NEEDED, which is the pleasant part. The ROM calls these
 * routines with their arguments as longs on the stack and takes the
 * answer in D0, and that is exactly the m68k C convention: a function
 * of one int32_t reads it from 4(sp) and returns in D0 without a shim
 * instruction being written. Register preservation comes free the same
 * way: the ABI's callee-saved set, d2-d7/a2-a6, is a superset of what
 * the ROM's own routines keep.
 *
 * EMPTY OF SHIMS. The 111 that were here moved to old-ports/rom3.c
 * with the routines they entered, because a shim is per-routine
 * content and belongs with its routine. What is left is the window's
 * entry symbol, which is infrastructure.
 *
 * SO THIS IMAGE SUBSTITUTES NOTHING AND THE PATCHED ROMSET IS ATARI'S
 * OWN CODE. That is a valid configuration, not a broken one, and it is
 * the baseline the rewrite starts from: the game runs entirely on the
 * ROM, every gate that compares a substituted routine has nothing to
 * compare, and the first routine to come back moves the count off zero
 * carrying its own oracle row. Nothing here can be passing for the
 * wrong reason, because nothing here is running.
 *
 * A RETURNING ROUTINE brings three things: the routine itself in
 * src/, its shim here, and its row in the oracle table. It is written
 * from Ghidra and the map, never by editing the copy in old-ports/ -
 * see docs/cleanup-intent.md, "The discipline around the work", for
 * why that rule is the one the rest depends on.
 */

/* The linker script's ENTRY, which this image has no use for: nothing
 * starts here, every shim is called from outside. It is first so that
 * a stray jump to the window's base lands on an rts rather than in the
 * middle of a shim. The patcher reads each shim's address out of the
 * ELF rather than assuming $30000, so nothing depends on which symbol
 * leads.
 *
 * `_rom3_entry` is a reserved identifier and named that way because it
 * is what the linker script reaches rather than C, the same reason
 * crt0.S has _cart_entry. The rule is right in general and wrong for
 * an entry point, so it is suppressed here and nowhere else. */
/* NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
void _rom3_entry(void);

/* NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
__attribute__((section(".rom3_shim"))) void _rom3_entry(void)
{
}
