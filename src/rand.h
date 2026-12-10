/* Sisyphus bounded PRNG (FUN_00013A98).
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Port of the cartridge bounded-random helper: step the
 * 16-bit LFSR once per bit of the bound, mask the stepped state with
 * a rotated pattern, and reduce mod the bound by repeated
 * subtraction. Written in portable C so the same source builds for
 * the 68010 cartridge and for the host-side parity test. Two
 * unreachable corners diverge from the ROM and stay that way:
 * a zero bound returns 0 here while the ROM returns the stepped
 * state, and the reduction compares unsigned while the ROM
 * compares signed (hanging at n == 0x8000). No caller in the
 * ROM or the port reaches either corner.
 */
#ifndef SISYPHUS_RAND_H
#define SISYPHUS_RAND_H

#include <stdint.h>

/* Advance *state and return a value in [0, n). A zero bound returns
 * 0 after stepping the state once. All arithmetic is 16-bit except
 * the 32-bit rotate of the 0xFFFF0000 mask pattern. */
uint16_t sis_rand(uint16_t *state, uint16_t n);

#endif
