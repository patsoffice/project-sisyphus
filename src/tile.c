/* $1A668, the bitstream tile-row decoder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN UNIT, FOR TWO MEASURED REASONS. It is a leaf whose locals are
 * candidates for SIS_REG pins, and src/cpuops.h's caveat is that a pin
 * is only safe inside a routine that calls nothing - keeping it apart
 * from code that does call out keeps that true by construction. And
 * src/upload.c, where both its callers live, holds two routines whose
 * sizes two sharp differentials depend on; the $1344C port's own header
 * records what appending to a busy unit did to a neighbor.
 */

#include <stdint.h>

#include "tile.h"

#include "cpuops.h"   /* bitwin16, the $1A694 shift count */
#include "membus.h"
#include "memmap.h"

/* One tile row. $1A68A sets the bound as dest + $48. */
#define TILE_WORDS 36

/* $1A668, tagged for tools/audit.py (FUN_0001A668).
 *
 * THE BITSTREAM TILE-ROW DECODER, and the hottest routine in the game:
 * both playfield painters in src/upload.c call it once per painted row,
 * 32 or 33 rows a build and 18 to 22 a strip.
 *
 * A TRUE LEAF. It calls nothing, reads two fixed ROM tables and the
 * three streams it is handed, and writes only the destination.
 *
 * THE CODE WORD IS 14 BITS, taken by $1A690 as a long read at the byte
 * cursor and shifted down by 18 minus the bit offset. Bit 13 selects
 * between one literal word and the four compressed forms; bits 12..10
 * then pick among those, and bits 9..7 carry a run length for the three
 * that have one. What each arm consumes differs, which is the whole
 * reason the bit offset is tracked rather than a word index:
 *
 *   bit 13 set    one literal word, 14 bits      $1A6BA
 *   bits 12..10 0 a run off the accumulator, 7   $1A6EE
 *   bits 12..10 7 one word from sis_tileword, 9  $1A714
 *   bits 12..10 <= 4   a run from sis_tilerun, 7 $1A74E
 *   otherwise     a run alternating $4D/$4E, 7   $1A782
 *
 * THE PEN STREAM IS RUN-LENGTH PAIRS, (count, value), and the value
 * becomes the HIGH BYTE of every word emitted - $1A6AC's `asl.w #8`.
 * One pair serves `count` words and is refetched when the counter runs
 * out, which can happen in the middle of a run as easily as between
 * codes, so the refill test sits inside every loop and not above them.
 *
 * IT OVERSHOOTS THE TILE. $1A78C tests the destination against dest+$48
 * only BETWEEN codes, never inside a run, so a run that starts at word
 * 35 writes up to seven words past the end. That is the ROM's behavior
 * and callers live with it; diff_1a668.rhai asserts the eight words
 * past $48 as well, because $48 alone cannot see whether the two
 * overshoot alike.
 *
 * THE ACCUMULATOR IS THE ONE DIVERGENCE, and it is deliberate. $1A684
 * clears D2 and D4 and NOT D6, so Atari's decoder begins each call
 * reading whatever its caller happened to leave in that register -
 * $16F6C saves D2-D5 and A2-A3 and never touches D6, so the value
 * arrives from further up still. A C port has nothing truthful to pass
 * for it: reproducing it would mean reproducing an uninitialized read.
 * This starts it at zero.
 *
 * WHAT MAKES THAT SAFE IS THE FORMAT, not an assumption about the
 * register. The accumulator is a delta predictor: the literal arm seeds
 * it ($1A6B4, when the literal's low bit is set) and the run arm emits
 * accumulator+1, +2, ... from it. A stream whose first code is an
 * accumulator run has no base to count from, so it cannot be a
 * conforming stream, and only such a stream can tell zero from D6.
 * diff_1a668.rhai pins `d6` to zero on the board for the same reason,
 * so the comparison is between equals.
 *
 * THE TWO TABLES ARE NOT ARGUMENTS. $1A678 and $1A67E are leas of two
 * constants; the old port in old-ports/tile.c passed them so host
 * fixtures could stage their own, which is four parameters the ROM does
 * not have. sis_tileword's 32 words are all reached. sis_tilerun's are
 * NOT: its arm runs only for bits 12..10 in 1..4, and the index is
 * those same bits doubled, so it reads words 1 to 4 and nothing else.
 * Word 0 belongs to the accumulator run's bit pattern, which takes the
 * other arm, and words 5 to 7 to the two arms past it. That is what the
 * map cell's open question was asking, and it is why the cell is ten
 * bytes rather than the sixteen the mask would allow.
 */
void sis_decode_tile(uint32_t dest, uint32_t bits, uint32_t pen)
{
    /* PINNED TO THE ROM'S OWN REGISTERS. src/cpuops.h carries the rule:
     * only inside a routine that calls nothing, which this is, and diff
     * the disassembly after adding one rather than trusting it. */
    SIS_REG(uint16_t *, dp, "a2") = SIS_AS(uint16_t, dest);
    SIS_REG(const uint8_t *, bp, "a3") = SIS_AS_CONST(uint8_t, bits);
    SIS_REG(const uint8_t *, pp, "a1") = SIS_AS_CONST(uint8_t, pen);
    SIS_REG(const uint16_t *const, end, "a4") =
        SIS_AS_CONST(uint16_t, dest) + TILE_WORDS;
    SIS_REG(const uint8_t *const, ta, "a0") =
        SIS_AS_CONST(uint8_t, SIS_TILEWORD_ADDR);
    SIS_REG(const uint8_t *const, tb, "a5") =
        SIS_AS_CONST(uint8_t, SIS_TILERUN_ADDR);
    SIS_REG(uint16_t, acc, "d6") = 0u;
    SIS_REG(uint16_t, b, "d4") = 0u;
    SIS_REG(uint16_t, hi, "d3") = 0u;
    SIS_REG(uint8_t, count, "d2") = 0u;

    /* $1A78C tests at the BOTTOM, and a tile is always at least one
     * code, so the body always runs. */
    do {
        const uint16_t v = bitwin16(rd_be32(bp), b);
        const uint16_t code = (uint16_t)(v & 0x1FFFu);
        const uint16_t cls = (uint16_t)(code & 0x1C00u);
        uint16_t k;

        if ((v & 0x2000u) != 0u) {
            /* $1A6A4: one literal word, and the low bit seeds the
             * accumulator with what the word itself carries. */
            if (count == 0u) {
                count = *pp++;
                hi = (uint16_t)((uint16_t)*pp++ << 8);
            }
            --count;
            if ((code & 1u) != 0u) {
                acc = (uint16_t)(code >> 1);
            }
            *dp++ = (uint16_t)(hi + (code >> 1));
            b = (uint16_t)(b + 14u);
        } else if (cls == 0u) {
            /* $1A6CC: a run counting up from the accumulator. */
            k = (uint16_t)(((code >> 7) & 7u) + 1u);
            do {
                if (count == 0u) {
                    count = *pp++;
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                ++acc;
                *dp++ = (uint16_t)(hi + acc);
            } while (--k != 0u);
            b = (uint16_t)(b + 7u);
        } else if (cls == 0x1C00u) {
            /* $1A6FA: one word out of sis_tileword. */
            if (count == 0u) {
                count = *pp++;
                hi = (uint16_t)((uint16_t)*pp++ << 8);
            }
            --count;
            *dp++ = (uint16_t)(hi + rd_be16(ta + ((code >> 4) & 0x3Eu)));
            b = (uint16_t)(b + 9u);
        } else if (cls <= 0x1000u) {
            /* $1A722: a run of one word out of sis_tilerun. The index is
             * read once, before the run and before the first refill. */
            const uint16_t sv = rd_be16(tb + ((code >> 9) & 0x0Eu));

            k = (uint16_t)(((code >> 7) & 7u) + 1u);
            do {
                if (count == 0u) {
                    count = *pp++;
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                *dp++ = (uint16_t)(hi + sv);
            } while (--k != 0u);
            b = (uint16_t)(b + 7u);
        } else {
            /* $1A752: a run alternating two adjacent words. $1A778
             * toggles with eor #3, which swaps $4D and $4E. */
            uint16_t u = (code & 0x400u) != 0u ? 0x4Du : 0x4Eu;

            k = (uint16_t)(((code >> 7) & 7u) + 1u);
            do {
                if (count == 0u) {
                    count = *pp++;
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                *dp++ = (uint16_t)(hi + u);
                u ^= 3u;
            } while (--k != 0u);
            b = (uint16_t)(b + 7u);
        }
        /* $1A784: bit 4 of the offset is the carry into the next word of
         * the stream, tested and cleared together by bclr. */
        if ((b & 0x10u) != 0u) {
            bp += 2;
        }
        b = (uint16_t)(b & 0xEFu);
    } while (dp < end);
}
