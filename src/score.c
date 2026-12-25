/* The score: $28608, which adds to it and asks for it to be drawn.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "score.h"

#include "memmap.h"
#include "players.h"
#include "recmap.h"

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
