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
#define BIOS_THUNK_4D98 0x0254u /* the video mode set */
#define BIOS_THUNK_2E18 0x0148u /* $28788's first per-frame service */
#define BIOS_THUNK_4CA0 0x015Au /* and its second, the video apply */
#define BIOS_THUNK_3F78 0x0160u /* and its third, the sound queue */
#define BIOS_THUNK_3874 0x0112u /* the formatter */
#define BIOS_THUNK_2B50 0x012Au /* the sound request */
#define BIOS_THUNK_41C8 0x01AEu /* the high score unpack */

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

#endif /* __m68k__ */

#endif /* SISYPHUS_BIOSABI_H */
