/* Sisyphus BIOS call ABI.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The motherboard BIOS publishes its services as a dense table of
 * 6-byte `JMP xxx.L` trampolines at $100-$257, in BIOS ROM. The real
 * cartridge calls the TRAMPOLINE, never the routine: that is the
 * stable ABI, and it is why Atari could move $2572 between BIOS
 * revisions while every cartridge kept calling $142.
 *
 * Not to be confused with the cartridge's OWN jump table at
 * $10000-$10053, which points the other way - it is how the BIOS
 * chains into us for the entry point and the VBLANK handler.
 *
 * The port models or stages these services in portable C so the host
 * tests can run without a 68k BIOS. That is the right call for the
 * host and the wrong one for the cartridge, where the real BIOS is
 * sitting in ROM: a staged blit that nobody performs draws nothing.
 * So on the cartridge the staging functions ALSO call through this
 * table, and the record they keep becomes the argument marshalling
 * rather than a dead end.
 *
 * Every argument layout below was pinned by a board differential
 * before it was used here; none of it is guessed.
 */
#ifndef SISYPHUS_BIOSABI_H
#define SISYPHUS_BIOSABI_H

#include <stdint.h>

/* Trampoline addresses, with the routine each one reaches. */
#define BIOS_THUNK_2572 0x0142u /* the word blitter */
#define BIOS_THUNK_3520 0x0200u /* the glyph blitter */
#define BIOS_THUNK_2A24 0x0100u /* blit and register */
#define BIOS_THUNK_4790 0x019Cu /* the operator audit fold */
#define BIOS_THUNK_472A 0x01CCu /* start a game */
#define BIOS_THUNK_4D98 0x0254u /* the video mode set */
#define BIOS_THUNK_2E18 0x0148u /* $28788's first per-frame service */
#define BIOS_THUNK_4CA0 0x015Au /* and its second, the video apply */
#define BIOS_THUNK_3F78 0x0160u /* and its third, the sound queue */
#define BIOS_THUNK_3874 0x0112u /* the formatter */
#define BIOS_THUNK_2B50 0x012Au /* the sound request */
#define BIOS_THUNK_41C8 0x01AEu /* the high score unpack */
#define BIOS_THUNK_2678 0x0118u /* the descriptor retire */
#define BIOS_THUNK_4686 0x01C6u /* the high score rank */
#define BIOS_THUNK_40D8 0x01A8u /* read one operator audit counter */

#ifdef __m68k__

/* Call a BIOS trampoline with `nargs` long arguments, and answer D0.
 *
 * args[0] lands at the routine's own sp+4, args[1] at sp+8 and so
 * on, which is the order every caller in the ROM pushes them in and
 * the order the differentials read them back in. The caller pops,
 * as the ROM does.
 *
 * The answer is whatever the routine left in D0, untouched by the
 * shim's own epilogue - which matters for $2A24, the only one of
 * these whose result the cartridge acts on.
 *
 * Implemented in src/biosabi.S rather than inline asm: the shim has
 * to save the registers a BIOS routine may clobber, push a variable
 * number of arguments, and recover the stack afterwards without
 * trusting any data register to survive the call. */
uint32_t bios_perform(uint32_t thunk, uint32_t nargs, const uint32_t *args);

/* The same call with NO ARGUMENTS, inline instead of through the shim.
 *
 * WHY THE SHIM COSTS WHAT IT DOES. It has to preserve d2-d7/a2-a5 for
 * its C caller, because that is what the ABI promises and a BIOS
 * routine honors none of it, so it saves all ten going in and reads
 * all ten back coming out at every call site, whether the caller had
 * anything in them or not. That is about 440 cycles an invocation,
 * measured on $28788's cycle row: two of these were the whole of that
 * routine's 1.16x, and taking both out dropped our leg from 6189
 * cycles to 3859 while the ROM leg kept doing the same BIOS work.
 * Written as inline asm with those registers in a CLOBBER LIST, the
 * compiler makes the caller the same guarantee and spills only what
 * the site actually holds live, which at $28788's three sites is
 * nothing at all.
 *
 * IT STOPS AT ZERO ARGUMENTS AND THAT IS A WALL, not a preference. An
 * argument has to reach the asm in a register, and an input operand
 * may not be allocated to a clobbered one: clobber every data and
 * address register and GCC answers "impossible constraints". Handing
 * them over as memory operands instead trades that hard error for a
 * quiet hazard, the compiler being free to render one sp-relative and
 * the pushes then moving the stack out from under it. The seven sites
 * in bios.c that pass arguments keep the shim, and the variadic one
 * could not leave it in any case.
 *
 * THE THUNK IS AN IMMEDIATE, which is what leaves every register free
 * to be clobbered: a `jsr` through an address register would need one
 * that the BIOS is then promised not to touch. Absolute-short reaches
 * all of them, every BIOS_THUNK_* above being well under $8000, and it
 * is the two-word call the ROM's own sites use.
 *
 * __volatile__ IS NOT DECORATION. Two of the three sites discard the
 * answer, so without it the asm has an unused output and GCC deletes
 * the call outright: dropping it leaves $28788 reaching $28A96 where
 * $148 should be, which diff_28788's call-order group reports.
 *
 * THE REGISTER LIST IS A CONTRACT AND NO GATE CAN VALIDATE IT. Planted
 * against sentinels, $148, $15A and $160 each preserve all ten, which
 * is why dropping d2, or every data register, from the list below
 * breaks nothing a check can see. The list stays broad anyway: a plant
 * takes ONE path through each service, these are motherboard routines
 * nothing in src/ transcribes, and narrowing the list on that evidence
 * would stake the compiler's register allocation on a window whose
 * inputs never varied. If it is ever worth narrowing, the probe that
 * justifies it is a plant per thunk per path, not this one.
 *
 * %a6 IS NOT IN THE LIST, and the ROM is why: $4790 links %a6, calls
 * $43D6, $5236, $40D8 and $4442, and goes on using -x(%a6) afterwards.
 * A BIOS routine that clobbered it would have broken Atari's own code.
 * biosabi.S leans on the same fact to park its stack pointer. */
#define bios_perform0(thunk) __extension__({                            \
    register uint32_t bios_answer_ __asm__("d0");                       \
    __asm__ __volatile__ (                                              \
        "jsr %c[bios_thunk_]:w"                                         \
        : "=d" (bios_answer_)                                           \
        : [bios_thunk_] "i" ((uint32_t)(thunk))                         \
        : "d1", "d2", "d3", "d4", "d5", "d6", "d7",                     \
          "a0", "a1", "a2", "a3", "a4", "a5", "cc", "memory");          \
    bios_answer_;                                                       \
})

#endif /* __m68k__ */

#endif /* SISYPHUS_BIOSABI_H */
