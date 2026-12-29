/* Sisyphus cartridge boot helpers.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The small routines around the cartridge entry that the board
 * runs at frame 245, once the motherboard BIOS has finished its
 * power-on self test and jumped flat to $10000.
 *
 * tests/phosphor/probe_boot.rhai measured the order: $100E0 and
 * $10146 are in the first burst, alongside the VBLANK handler and
 * the display publish chain. See project-sisyphus-s2n.
 *
 * STRUCT sis_boot IS GONE, and with it the two ports that took it.
 * It carried five addresses as fields so that a host fixture could
 * place them, which is the shape AGENTS.md bars: the five are map
 * cells, three of them named here before this file existed. Neither
 * old port was ever wired into a shim, so deleting them changed no
 * image; $100E0's replacement below is written from the ROM.
 */
#ifndef SISYPHUS_BOOT_H
#define SISYPHUS_BOOT_H

#include <stdint.h>

#include "bios.h"

/* The staged $4D98 record, read by the host vectors. File scope
 * rather than a local because `n` counts calls, as sis_coin_blit
 * does for the blit service. */
extern struct bios_vmode sis_boot_vmode;

/* The staged $2A24 record for $1464A's two banners, exported for the
 * reason src/credits.h gives for sis_credit_blits: on the cartridge the
 * BIOS registers the descriptor itself and this goes unread, so it is
 * the only thing a host vector can assert a banner by. */
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_boot_blits;
#endif

/* $100E0: hand the page word to the BIOS video service, then bump
 * the pass count, clear the flag byte and arm sis_snd_disable at
 * 300.
 *
 * The two longs $100E0 pushes are the page word, zero-extended, and
 * a zero; only their low words reach $4D98. The zero is what ends up
 * at $FE0000, which is why the staged record carries it rather than
 * dropping it. */
void sis_boot_screen(void);

/* $10146: pop one event and fold it into the three cells above.
 *
 * Four paths, in the order the ROM tests them:
 *
 *   the ring is empty                 -> nothing moves
 *   timer armed and the event is 255  -> clear the timer
 *   flag set and the event is 0 mod 8 -> clear the flag and count
 *   otherwise                         -> bump the count
 *
 * The first two tests are an AND, not a chain: $1015A falls through
 * to the flag arm when the timer is clear, and $10160 falls through
 * to the same place when the event is not 255. A reading that treats
 * an armed timer as swallowing the event is wrong, and
 * diff_boot_entry.rhai has the vector that separates them. */
void sis_boot_poll(void);

/* $1464A: the one-shot cold-boot init, and the board's two power-on
 * banners. Single caller, $117B2, which runs it once before attract.
 *
 * Four parts: a long run of cell writes and a two-record pass over the
 * player slots and the marble records; the interrupt unmask; then the
 * two banners; then the operator counters and the high-score check.
 *
 * BOTH BANNERS ARE HEALTH CHECKS, which is what the two descriptors say
 * and what makes the rest of the routine read straight.
 *
 * sis_faultcode decides the first one. $100A8, the ordinary entry,
 * stores -1 and the whole block is skipped; $100D8, the fault gate,
 * stores the exception number D0 carried, and a code of exactly zero
 * puts "SOFTWARE EXCEPTION ERROR" up for 30 ticks or until a start
 * button is pressed. A positive code still clears sis_master and loads
 * the level palette but shows nothing.
 *
 * sis_snd_disable decides the second. $100E0 arms it at 300 and the
 * only thing that clears it is the 255 event the BIOS video service
 * posts, which $10146 pops; so a board whose 6502 came up has it at
 * zero by the time the 60-frame hold is done, and one whose 6502 did
 * not gets "6502 NOT RESPONDING!".
 *
 * AND THAT SECOND LOOP CANNOT END ITSELF. It waits a frame, decrements
 * the cell, and when its OWN decrement reaches zero calls $100E0, which
 * arms the cell at 300 again. The exit at $14842 is taken only when the
 * cell is ALREADY zero after a wait, so what ends it is the sound board
 * answering. On a dead one the banner just stays up, which is the whole
 * intent. A HOST CALLER MUST THEREFORE CLEAR sis_snd_disable FROM ITS
 * FRAME-WAIT STUB, or stage it at zero to skip the block.
 *
 * THE TWO HIGH-SCORE CHECKS ARE EXCLUSIVE, not sequential. $14900 is a
 * BRA past the second pair, so a blank record at rank 0 runs
 * sis_scores_default(0) and goes straight to the sound cue; only an
 * OCCUPIED rank 0 leads to the rank-4 check at all. */
void sis_boot_init(void);

#endif /* SISYPHUS_BOOT_H */
