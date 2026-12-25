/* Host groups for $15884, the cue pair, and $158AC, the gate below it.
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

/* THE CUES ARE COUNTED AND ORDERED, not queued. The stub stands one
 * level lower than it used to: $158AC is a port now, so what is counted
 * here is what reaches $23C, the driver write itself, which is the one
 * call on this path that cannot be written in C.
 *
 * SO GROUPS A THROUGH D ARE NOW TESTING TWO ROUTINES AT ONCE, the pair
 * and the gate beneath it, and they stage sis_snd_disable at zero for
 * that reason: a suppressed gate would show as both cues vanishing and
 * would read exactly like a broken $15884. */
#define CUES_MAX 8
static int32_t cue[CUES_MAX];
static int n_cue;

void sis_rom_23c(int32_t sound)
{
    if (n_cue < CUES_MAX) {
        cue[n_cue] = sound;
    }
    n_cue++;
}

int main(void)
{
    sis_snd_disable = 0;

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

    /* ---- E: $158AC's gate ------------------------------------------ */
    {
        /* E1: A CLEAR WORD LETS THE CUE THROUGH, unchanged. */
        n_cue = 0;
        sis_snd_disable = 0;
        sis_sound_request(0x2A);
        assert(n_cue == 1);
        assert(cue[0] == 0x2A);

        /* E2: ANY NONZERO WORD DROPS IT, and the test is of the WHOLE
         * word. $FF00 has a zero low byte, so a byte read here sends the
         * cue the board suppresses: that is the mistake the map note
         * records, where the count at $4003B8 ran from 300 down and
         * spent most of its life with a low byte of its own. */
        n_cue = 0;
        sis_snd_disable = 0xFF00;
        sis_sound_request(0x2A);
        assert(n_cue == 0);

        /* E3: AND A LOW BYTE ALONE DROPS IT TOO, so E2 is not passing
         * because the port reads the high byte instead. */
        n_cue = 0;
        sis_snd_disable = 0x0001;
        sis_sound_request(0x2A);
        assert(n_cue == 0);

        /* E4: ONLY THE LOW BYTE OF THE CUE IS READ. $158AC's own read is
         * `move.b (0x7,SP)`, so $1234 arrives as $34. */
        n_cue = 0;
        sis_snd_disable = 0;
        sis_sound_request(0x1234);
        assert(n_cue == 1);
        assert(cue[0] == 0x34);

        /* E5: AND THAT BYTE IS SIGN-EXTENDED, twice, before it goes
         * out: $158BC and $158BE are `ext.w` then `ext.l`, so a cue of
         * $80 reaches the driver as $FF80 rather than as $0080. Nothing
         * in the ROM passes one that high, which is why this is the
         * group's last assertion and not its first: it pins the
         * instructions rather than a behavior anyone depends on. */
        n_cue = 0;
        sis_sound_request(0x80);
        assert(n_cue == 1);
        assert(cue[0] == (int32_t)0xFFFFFF80);
    }

    printf("test_sndcue: ok\n");
    return 0;
}
