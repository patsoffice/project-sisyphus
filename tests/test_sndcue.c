/* Host groups for $15884, the sound cue pair.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "memmap.h"
#include "recmap.h"
#include "romcall.h"
#include "sndcue.h"

/* THE CUES ARE COUNTED AND ORDERED, not queued: $158AC is the frontier
 * call, and what this routine owns is which numbers go through it and
 * how many times. */
#define CUES_MAX 8
static int32_t cue[CUES_MAX];
static int n_cue;

void sis_rom_158ac(int32_t sound)
{
    if (n_cue < CUES_MAX) {
        cue[n_cue] = sound;
    }
    n_cue++;
}

int main(void)
{
    /* A: OFF LEVEL 2 BOTH CUES GO, in order. */
    {
        n_cue = 0;
        sis_level = 0;
        sis_15884();
        assert(n_cue == 2);
        assert(cue[0] == 0x3A);
        assert(cue[1] == 0x3B);
    }

    /* B: ON LEVEL 2 THE SECOND IS HELD, and the first still goes. The
     * branch is `beq` past the second call only, so a port that
     * returned early would also lose $3A. */
    {
        n_cue = 0;
        sis_level = 2;
        sis_15884();
        assert(n_cue == 1);
        assert(cue[0] == 0x3A);
    }

    /* C: THE LEVELS EITHER SIDE DO NOT HOLD IT. 1 and 3 both send two,
     * so the test is equality with 2 and not a range. */
    {
        n_cue = 0;
        sis_level = 1;
        sis_15884();
        assert(n_cue == 2);

        n_cue = 0;
        sis_level = 3;
        sis_15884();
        assert(n_cue == 2);
    }

    /* D: THE WHOLE WORD IS COMPARED. $402 has 2 in its low byte and is
     * not level 2, so a byte read here holds the second cue and this
     * group fails. The ROM's own test is `cmp.w`. */
    {
        n_cue = 0;
        sis_level = 0x402;
        sis_15884();
        assert(n_cue == 2);
    }

    printf("test_sndcue: ok\n");
    return 0;
}
