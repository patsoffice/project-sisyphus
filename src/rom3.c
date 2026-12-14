/* Shims that let the genuine ROM call our ports.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Built into the ROM3 window at $30000 by rom3.ld, never into the
 * cartridge image. A patched call site in the Atari ROM reaches one
 * of these instead of its own routine, so the real game drives our
 * code with its real inputs in its real order - see rom3.ld for why
 * that is worth having and tests/phosphor/callrec.rhai for how the
 * two runs are compared.
 *
 * NO ASSEMBLY NEEDED, which is the pleasant part. The ROM calls these
 * routines with their arguments as longs on the stack and takes the
 * answer in D0, and that is exactly the m68k C convention: a function
 * of one int32_t reads it from 4(sp) and returns in D0 without a shim
 * instruction being written. Register preservation comes free the
 * same way - the ABI's callee-saved set, d2-d7/a2-a6, is a superset
 * of what the ROM's own routines keep.
 *
 * A shim therefore does one thing: supply the context our port takes
 * and the ROM's does not, because the ROM spells its addresses as
 * instruction literals where we carry them in a struct.
 *
 * ORDER IS PART OF THE CONTRACT. rom3.ld puts .rom3_shim first and
 * the call-site patcher writes these addresses into the ROM, so a
 * shim that moved between builds would strand every patch. Add at the
 * end, never in the middle.
 */
#include <stdint.h>

#include "terrain.h"

/* Prototypes for the shims. Nothing in this image calls them - the
 * patched ROM does - but -Wmissing-prototypes is right to ask, and a
 * declaration is the only place their ABI is written down in C. */
/* The leading underscore is deliberate and stays: this is the symbol
 * rom3.ld's ENTRY() names, and the convention marks a name the LINKER
 * reaches rather than C - the same reason crt0.S has _cart_entry. The
 * reserved-identifier rule is right in general and wrong for an entry
 * point, so it is suppressed here and nowhere else. */
/* NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
void _rom3_entry(void);
int32_t rom3_1abd4(int32_t key);
void rom3_1a9cc(uint32_t dst, uint32_t src);

/* The image base, as board.c spells it: NULL, with every address
 * absolute, which is what makes our C run on a board at all. */
#define ROM3_MEM ((uint8_t *)0)

/* $1ABD4's two bounds, the longs at $40065A and $40065E holding the
 * first and last entry's addresses.
 *
 * DUPLICATED FROM board.c's board_build.tclass.search, and that is a
 * debt rather than a decision: `make ramaudit` exists because this
 * tree has 38 work-RAM cells named by more than one context, and this
 * adds two more. Referencing board_build itself would pull board.c's
 * whole object in behind it, which defeats the point of linking only
 * a routine's closure. The fix is for ramaudit to read this file too,
 * so the two spellings cannot drift unnoticed. */
static const struct sis_tsearch rom3_1abd4_search = {
    .base = 0x40065Au,
    .end = 0x40065Eu
};

/* The linker script's ENTRY, which this image has no use for: nothing
 * starts here, every shim is called from outside. It is first so that
 * a stray jump to the window's base lands on an rts rather than in the
 * middle of a shim. The patcher reads each shim's address out of the
 * ELF rather than assuming $30000, so nothing depends on which symbol
 * leads. */
__attribute__((section(".rom3_shim"))) void _rom3_entry(void)
{
}

/* $1ABD4: the banked table search. A true leaf - it calls nothing -
 * which is why it is the first one substituted. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1abd4(int32_t key)
{
    return sis_1abd4(ROM3_MEM, &rom3_1abd4_search, key);
}

/* $1A9CC: pack a terrain strip into the playfield's bitplane form.
 * A true leaf like $1ABD4 - every helper it uses is a static inline -
 * and APPENDED rather than inserted, because a shim's address is what
 * the call-site patcher writes and moving one would need every patch
 * recomputed.
 *
 * NO CONTEXT, which is the point of taking this one second. $1ABD4
 * needed its two bounds duplicated from board.c, and that debt is
 * still sitting above. This routine's whole input is two stack
 * arguments, so there is nothing to duplicate: the ROM reads them at
 * $4(A7) and $8(A7), which is exactly where the m68k C convention puts
 * them, so the shim is a plain call with no assembly.
 *
 * VOID, so the comparison is not D0. It writes 54 bytes to `dst` -
 * five rounds of ten and one of four - and that written region is the
 * answer tests/phosphor/ab_sub.rhai has to compare. */
__attribute__((section(".rom3_shim"))) void rom3_1a9cc(uint32_t dst,
                                                       uint32_t src)
{
    sis_1a9cc(ROM3_MEM, dst, src);
}
