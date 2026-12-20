/* Sisyphus bounded PRNG (FUN_00013A98).
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Port of the cartridge bounded-random helper: step the
 * 16-bit LFSR once per bit of the bound, mask the stepped state with
 * a rotated pattern, and reduce mod the bound by repeated
 * subtraction. Written in portable C so the same source builds for
 * the 68010 cartridge and for the host-side parity test.
 *
 * NO CORNERS DIVERGE ANY MORE, AND THE TWO THAT DID WERE A SECOND
 * PORT. This file used to record that "a zero bound returns 0 here
 * while the ROM returns the stepped state, and the reduction compares
 * unsigned while the ROM compares signed", holding both unreachable.
 * They were unreachable; they were also exactly the two things
 * src/collide.c modelled in sis_randb, a FAITHFUL port of the same $13A98
 * this one claims. make coverage calls that TWO PORTS OF ONE ROUTINE
 * and it is right - the pair can only drift. sis_randb is gone and
 * this one matches the ROM in both corners, including the hang at
 * n == 0x8000.
 */
#ifndef SISYPHUS_RAND_H
#define SISYPHUS_RAND_H

#include <stdint.h>

/* Advance *state and return a value in [0, n). A zero bound returns
 * the STEPPED STATE, as the ROM does. All arithmetic is 16-bit except
 * the 32-bit rotate of the 0xFFFF0000 mask pattern, and the reduction
 * compares signed, so an n with bit 15 set behaves as it does on the
 * machine - src/t6g.c reaches that with n = $A000. */
uint16_t sis_rand(uint16_t *state, uint16_t n);

#endif
