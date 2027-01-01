/* cart.h - the cartridge's own entry points.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_CART_H
#define SISYPHUS_CART_H

#include <stdint.h>

/* THE THREE THINGS src/crt0.S CALLS THAT NO ROM ROUTINE PROVIDES.
 *
 * Everything else the cartridge runs is a port of an Atari routine and
 * is reached through its own header. These are not: they are the seam
 * between the reset vector and the ported top level, and Atari's
 * equivalents are the reset handler's prologue rather than named
 * routines, so there is nothing here to be faithful to.
 *
 * WHY THEY LIVE OUTSIDE ROM3_SRCS. In the ROM3 arrangement the game
 * boots on Atari's ROM and jumps into our window, so the reset vector
 * is never ours and none of this is reached. Compiling it there would
 * put three cells into sis_work_free, which has 146 bytes of headroom
 * over Atari's stack and no reason to spend them on a build that
 * cannot use them. lint-c and analyze still read this file, so it
 * cannot rot unnoticed. */

/* crt0.S writes all three directly, so each needs the storage class
 * the handler assumes. uint32_t and not long: long is 32 bits on the
 * 68010 and 64 on an x86-64 host, and the counter has to wrap the same
 * way wherever it is observed. */
extern volatile uint32_t vblank_count;
extern volatile unsigned char tick_flag;
/* Written by crt0.S's trap park only; stays zero on a clean boot. */
extern volatile unsigned short trap_marker;

/* $100B0, the tail both ways in share: the cell writes the entry makes
 * before the cold boot. The stack pointer is passed in because it is
 * the one value only the assembly side knows, and `code` because the
 * two entries differ in nothing else - crt0.S's _reset passes -1 for
 * the ordinary boot, _faultgate passes the BIOS stub's D0 for a
 * fault, and src/boot.c reads the byte back three ways. */
void sis_board_entry(uint32_t sp, uint32_t code);

/* The VBLANK body, after crt0.S has counted the frame, set the tick,
 * pet the watchdog and acked the latch. */
void sis_board_vblank(void);

int main(void);

/* THE THREE LABELS THE BIOS PRINTS IN ITS INPUT SELF TEST. crt0.S's
 * cartridge config block holds a pointer to each at $10074, and
 * assembly cannot carry a C literal, so each needs a name. Atari's are
 * at $22EC6, $22ED6 and $22EE6: three NUL-terminated strings in
 * sixteen-byte slots, inside the $1D35F data run. */
extern const char sis_str_player_1_start[];
extern const char sis_str_player_2_start[];
extern const char sis_str_trakball[];

#endif /* SISYPHUS_CART_H */
