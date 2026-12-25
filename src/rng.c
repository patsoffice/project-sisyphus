/* $13A98: the bounded random, and the LFSR behind it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "rng.h"

#include "cpuops.h"
#include "memmap.h"
#include "recmap.h"

/* $13A98, tagged for tools/audit.py (FUN_00013a98).
 *
 * THE GAME'S ONLY RANDOM. Twenty call sites, two of them through a
 * register, and every other routine that looked like it carried a seed
 * was carrying this cell's address: the map note on sis_rng records
 * struct sis_foe's `rng` field and the wave contexts as exactly that
 * mistake.
 *
 * ONE ADVANCE PER BIT OF THE BOUND, which is the part that is easy to
 * miss. The loop at $13AAC runs until the bound's low word shifts to
 * zero, so a bound of 4 advances the LFSR three times and a bound of
 * $100 advances it nine, and the two therefore consume the sequence at
 * different rates. The same loop builds the mask in D3 by rotating
 * $FFFF0000 left, so after k advances the low word holds k set bits.
 *
 * THE FEEDBACK IS BIT 6 OF THE FOLDED BYTE. $13AAC through $13ABA fold
 * the seed's halves together with an `eor.b`, substitute $40 when that
 * is zero, and then `asl.b #2` so the X flag carries what was bit 6 into
 * `roxl.w`. The $40 substitution is what keeps a seed of 0 from locking
 * the generator: folded to zero it would otherwise shift in zeros
 * forever.
 *
 * THE BOUND IS TESTED AS A LONG AND USED AS A WORD. $13AC8 reloads it
 * with `move.l` and branches on the whole long being zero, while the
 * shift, the mask and the reduction are all `.w`. A bound of $10000
 * therefore passes the zero test, masks to one bit and then reduces
 * against a word of zero, which never terminates: the ROM hangs there
 * and so does this. No call site passes one, and a guard here would be
 * a branch no test could ever reach.
 *
 * 1.30x AND THE GAP IS THE X FLAG, which is worth writing down because
 * two attempts to close it failed and the next reader should not spend
 * them again. The advance is five instructions here against the ROM's
 * three: `asl.b #2` and `roxl.w #1` carry bit 6 into the seed through
 * the X flag, and C has no way to say that, so it becomes a shift, an
 * and, and an or. Pinning the mask accumulator to D3 with SIS_REG made
 * it WORSE, 1.37x, and deriving the mask from a step count at the end
 * instead of rotating it in the loop measured 1.32x. The mask was never
 * where the cycles were.
 *
 * THE REDUCTION IS SIGNED. $13AD0 is `cmp.w D0w,D1w` with `bgt`, so an
 * answer that masked to a negative word is returned as it stands rather
 * than reduced: only a bound of $8000 or above gives a sixteen-bit mask,
 * and then half the answers come back negative. An unsigned comparison
 * would loop subtracting until the value went positive, which is not
 * what the board does.
 */
int16_t sis_rand(int32_t bound)
{
    uint16_t seed = sis_rng;
    uint16_t mask = 0;
    uint16_t left = (uint16_t)bound;
    int16_t width = (int16_t)bound;
    int16_t answer;

    do {
        uint8_t fold = (uint8_t)((seed >> 8) ^ seed);

        if (fold == 0u) {
            fold = 0x40u;
        }

        seed = (uint16_t)((uint16_t)(seed << 1) | ((fold >> 6) & 1u));
        mask = (uint16_t)((uint16_t)(mask << 1) | 1u);
        left = (uint16_t)(left >> 1);
    } while (left != 0u);

    sis_rng = seed;

    if (bound == 0) {
        return (int16_t)seed;
    }

    answer = (int16_t)(seed & mask);

    /* THE SUBTRACTION GOES THROUGH UNSIGNED and the comparison does not.
     * $13AD4 is a `sub.w`, which wraps, and C's signed subtraction does
     * not: a bound of $8000 or above makes the test at $13AD0 true
     * forever and the ROM loops adding $8000 to itself, which is a hang
     * rather than a value but is still not undefined. Writing the
     * subtract on int16_t would be, and GCC acts on that. */
    while (width <= answer) {
        answer = (int16_t)((uint16_t)answer - (uint16_t)width);
    }

    return answer;
}
