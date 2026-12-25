/* The score: $28608, which adds to it and asks for it to be drawn.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "score.h"

#include "membus.h"  /* wr_be32, for the animation pointer at +$D4 */
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "romdata.h" /* sis_awarddelta and sis_awardanim */

/* $28608, tagged for tools/audit.py (FUN_00028608).
 *
 * CREDIT A SLOT AND ASK FOR THE NUMBER TO BE REDRAWN. Six
 * instructions: add the amount to the slot's score, then set this
 * slot's bit in the request byte. $28624 is the other half, and
 * reading the two together is what names the field: it walks the
 * slots, and for every bit that is set it hands THAT SLOT'S +$BC to
 * the number printer at $28E3C and clears the byte.
 *
 * THE BIT IS THE SLOT'S OWN INDEX, from +$19, so the request byte
 * carries one bit per player rather than a count. $28624 rebuilds the
 * same bit from its loop counter and ANDs, so a port that numbered the
 * bits differently would upload the wrong slot's score or none.
 *
 * THE SHIFT IS A 68010 SHIFT, which is the one place this cannot be
 * written as plain C. `asl.l D1,D0` takes its count modulo 64 and
 * answers zero for any count from 32 to 63, where C's `<<` is
 * undefined past 31. An index of $20 therefore requests nothing at
 * all, and an index of $40 requests bit 0: both are reachable only
 * through a corrupt record, but a port that let the compiler choose
 * would be choosing on a path the ROM has already decided.
 *
 * ONLY THE LOW BYTE LANDS. $2861C is `or.b`, so bits 8 and above of
 * the shifted long are dropped before they reach the request byte;
 * an index of 8 or more asks for nothing.
 *
 * Writing the shift as a bare `1u << index` is not merely imprecise:
 * group E3 in tests/test_score.c reports "shift exponent 32 is too
 * large" under UBSan as soon as the guard goes. */
void sis_score_add(struct sis_player_rec *rec, int32_t delta)
{
    uint8_t shift = (uint8_t)(rec->index & 0x3Fu);
    uint32_t bit = shift < 32u ? (uint32_t)1u << shift : 0u;

    rec->score += (uint32_t)delta;
    sis_score_request[0] |= (uint8_t)bit;
}

/* $285B0, tagged for tools/audit.py (FUN_000285b0).
 *
 * PAY AN AWARD AND START ITS ANIMATION. The number it takes selects
 * both: the amount from sis_awarddelta, which goes straight to
 * $28608, and the animation from sis_awardanim, which goes to the
 * slot's +$D4 where $26F3E finds it. The four bytes after that are
 * the animation's own state, reset so it starts from the top.
 *
 * THE AWARD NUMBER IS A BYTE. $285B8 reads it from the pushed long's
 * low byte, so $103 and 3 are the same award; the eight call sites
 * pass 0 through 13 and the narrowing is what a group can see.
 *
 * ITS SIGN EXTENSION IS NOT OBSERVABLE HERE, and saying so is better
 * than implying a fidelity this cannot have. $285BE does sign-extend,
 * so $FF would index one entry BEFORE each table; but our tables are
 * ROM3 rodata, and what lies before them is our own data rather than
 * the cartridge bytes Atari's read. Every number in range reads the
 * same entry either way, and no number out of range can be faithful,
 * so there is nothing for a test to pin and no group claims it.
 *
 * THE AMOUNT IS SIGN-EXTENDED TOO, at $285CC, before it is pushed as
 * a long. The three awards that pay zero are not special here: they
 * still call $28608, which still sets the slot's request bit, so the
 * number on screen is redrawn with the same value.
 *
 * +$68, +$69 AND +$70 ARE WRITTEN AND NOT NAMED. $285EC, $285F0 and
 * $285F4 clear two of them and put $FF in the third, and players.h
 * spells all three as reserved bytes because no reader in this tree
 * has landed. $27796 reads +$68 as a signed byte and adds it to a
 * sprite index, which says what it is for without saying what to call
 * it; the port writes the three bytes the ROM writes. */
void sis_award(struct sis_player_rec *rec, int32_t award)
{
    int8_t n = (int8_t)award;

    sis_score_add(rec, sis_awarddelta[n]);
    wr_be32(rec->res_D4, sis_awardanim[n]);
    rec->unk_70 = 0;
    rec->res_68[0] = 0;
    rec->res_68[1] = 0xFF;
    rec->flag_d8 = 1;
}
