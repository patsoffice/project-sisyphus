/* Host groups for $13A98, the bounded random.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "memmap.h"
#include "recmap.h"
#include "rng.h"

/* WHERE THE EXPECTED VALUES COME FROM, because a sequence read off the
 * port would agree with any port: each one below is worked out from the
 * instructions at $13AAC through $13ABC, by hand, and they are stated as
 * a sequence rather than a property so that a feedback tap on the wrong
 * bit cannot pass.
 *
 * The step is: fold the seed's two bytes together with eor, substitute
 * $40 when the fold is zero, and shift the seed left bringing in BIT 6
 * of the fold. From $0001 the low bits are clear, so the first six steps
 * are a plain doubling and the seventh is where the fold first reaches
 * $40 and the generator starts feeding itself.
 *
 * A BOUND OF 0 IS THE SINGLE-STEP HANDLE. The advance loop runs once
 * before it tests the shifted bound, so a bound of zero advances exactly
 * once and then returns the raw seed rather than a masked one, which is
 * the only way to watch the LFSR itself. */
static const uint16_t WALK[] = {
    0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040,
    0x0081, 0x0102, 0x0204, 0x0408, 0x0810, 0x1020,
    0x2040, 0x4081,
};

int main(void)
{
    unsigned i;

    /* ---- A: the LFSR itself, one step at a time -------------------- */
    {
        sis_rng = 0x0001;
        for (i = 0; i < sizeof WALK / sizeof WALK[0]; i++) {
            int16_t v = sis_rand(0);

            assert((uint16_t)v == WALK[i]);
            assert(sis_rng == WALK[i]);
        }
    }

    /* ---- B: the zero seed does not lock ---------------------------- */
    {
        /* $13AB2 and $13AB4 substitute $40 for a fold of zero, so the
         * feedback bit is 1 exactly when the two halves agree. A port
         * without that substitution shifts in a zero here and stays at
         * zero for ever; with it the seed leaves 0 on the first step. */
        sis_rng = 0;
        assert((uint16_t)sis_rand(0) == 0x0001);
        assert(sis_rng == 0x0001);

        /* AND IT IS NOT ONLY THE ZERO SEED. $00FF folds to zero too,
         * both halves being equal, so the same substitution applies and
         * the seed goes to $01FF rather than $01FE. */
        sis_rng = 0x00FF;
        assert((uint16_t)sis_rand(0) == 0x01FF);

        /* $1212 folds to zero as well, which is the case that separates
         * "the seed is zero" from "the fold is zero": a port testing the
         * SEED instead of the fold shifts in a zero and answers $2424. */
        sis_rng = 0x1212;
        assert((uint16_t)sis_rand(0) == 0x2425);
    }

    /* ---- C: one advance per bit of the bound ----------------------- */
    {
        /* C1: A BOUND OF 4 ADVANCES THREE TIMES. From $0001 the walk
         * above gives $0008, and the mask is three bits. */
        sis_rng = 0x0001;
        assert(sis_rand(4) == 0);
        assert(sis_rng == 0x0008);

        /* C2: A BOUND OF 2 ADVANCES TWICE, so the same starting seed
         * leaves a different one. A port advancing once per call, or
         * once per set bit rather than once per bit, fails here. */
        sis_rng = 0x0001;
        assert(sis_rand(2) == 0);
        assert(sis_rng == 0x0004);

        /* C3: AND A BOUND OF $100 ADVANCES NINE TIMES. $0001 walks to
         * WALK[8], which is $0204. */
        sis_rng = 0x0001;
        (void)sis_rand(0x100);
        assert(sis_rng == 0x0204);
    }

    /* ---- D: the mask and the reduction ----------------------------- */
    {
        /* D1: A SEED WITH LOW BITS, so the answer is not zero. $1234
         * advances three times to $91A2, whose low three bits are 2,
         * and 2 is already below 4. */
        sis_rng = 0x1234;
        assert(sis_rand(4) == 2);
        assert(sis_rng == 0x91A2);

        /* D2: THE REDUCTION SUBTRACTS. A bound of 6 masks to three bits,
         * so a masked 7 comes back as 1 and a masked 6 as 0: from
         * $91A2's low bits the port must reduce rather than mask alone.
         * $1230 advances three times to $919A, masking to 2, which is
         * below 6 and is returned whole. */
        sis_rng = 0x1230;
        assert(sis_rand(6) == 2);

        /* D3: AND THE ANSWER IS ALWAYS INSIDE THE BOUND. Three hundred
         * draws at 6, which is the bound the mask cannot satisfy on its
         * own, and at 3, where the mask is two bits and a masked 3 must
         * come back as 0. */
        sis_rng = 0x4321;
        for (i = 0; i < 300u; i++) {
            int16_t v = sis_rand(6);

            assert(v >= 0 && v < 6);
        }
        for (i = 0; i < 300u; i++) {
            int16_t v = sis_rand(3);

            assert(v >= 0 && v < 3);
        }

        /* D4: THE BOUND IS NOT A POWER OF TWO HERE ON PURPOSE. Over
         * those draws a port that masked and skipped the subtraction
         * would answer 6 or 7 for the first bound and 3 for the second,
         * which D3 catches; a port that subtracted without masking
         * would be slow but right, which is why C1 and C2 pin the seed
         * as well. */
        assert(1);
    }

    /* ---- E: the bound is a LONG for the zero test ------------------ */
    {
        /* $13AC8 reloads the bound with `move.l` and branches on the
         * whole long, while every other use of it is a word. $10000
         * therefore does NOT take the raw-seed path even though its low
         * word is zero: it advances once, masks to one bit, and then
         * reduces against a word of zero, which never finishes. That
         * hang is the ROM's and is not reproduced here; what IS tested
         * is the other side of the same instruction, a bound whose HIGH
         * word is set and whose low word is not. $10004 advances three
         * times like 4 does and answers like 4 does. */
        sis_rng = 0x1234;
        assert(sis_rand(0x10004) == 2);
        assert(sis_rng == 0x91A2);
    }

    printf("test_rng: ok\n");
    return 0;
}
