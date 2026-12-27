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

/* THE THUNK ANSWERS, and the stub answers whatever a group chooses so
 * that the forwarding can be pinned both ways. On the board it is 1
 * when the latch took the word and 0 when the driver stayed busy for
 * 255 tries. */
static int32_t thunk_answer;

int32_t sis_rom_23c(int32_t sound)
{
    if (n_cue < CUES_MAX) {
        cue[n_cue] = sound;
    }
    n_cue++;
    return thunk_answer;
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

        /* E3b: THE ANSWER IS FORWARDED, not invented. $117B2's coin
         * path branches on it, and the port returned nothing until
         * that routine arrived: the suppressed path answers 0 where
         * the other hands back whatever the thunk gave. */
        n_cue = 0;
        sis_snd_disable = 0;
        thunk_answer = 1;
        assert(sis_sound_request(0x2A) == 1);
        thunk_answer = 0;
        assert(sis_sound_request(0x2A) == 0);
        thunk_answer = 0x1234;
        assert(sis_sound_request(0x2A) == 0x1234);
        assert(n_cue == 3);

        /* AND THE SUPPRESSED PATH ANSWERS 0 whatever the thunk would
         * have said, which is $158B8's own `moveq #0,D0`. */
        n_cue = 0;
        sis_snd_disable = 1;
        thunk_answer = 0x5A;
        assert(sis_sound_request(0x2A) == 0);
        assert(n_cue == 0);
        sis_snd_disable = 0;
        thunk_answer = 0;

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

    /* ---- F: $288F8's three arms ------------------------------------ */
    {
        /* F1: THE TWO BOUNDARIES, FROM BOTH SIDES. 24 and 23 separate
         * the first arm from the second, 12 and 11 the second from the
         * third. Reading the ROM's `cmp.w timer,D0` plus `bgt` as
         * `count > 24` moves both by one and fails here, which is the
         * whole reason the group is written as four calls and not two.
         */
        static const struct {
            int16_t count;
            int32_t want;
        } steps[] = {
            { 25, 0x67 }, { 24, 0x67 }, { 23, 0x65 }, { 13, 0x65 },
            { 12, 0x65 }, { 11, 0x61 }, { 0, 0x61 },
        };
        unsigned k;

        for (k = 0; k != sizeof steps / sizeof steps[0]; k++) {
            n_cue = 0;
            sis_snd_disable = 0;
            sis_snd_timer = steps[k].count;
            sis_288f8();
            assert(n_cue == 1);
            assert(cue[0] == steps[k].want);
        }

        /* F2: AND IT ALWAYS ASKS FOR EXACTLY ONE. A port that fell
         * through from one arm to the next would leave two cues here;
         * the ROM's three `bra`s are what rule that out. */
        n_cue = 0;
        sis_snd_timer = 24;
        sis_288f8();
        assert(n_cue == 1);

        /* F3: A NEGATIVE COUNT TAKES THE LAST ARM, because both
         * comparisons are signed. An unsigned read would see $FFFF as
         * 65535 and ask for $67, which is the loudest of the three. */
        n_cue = 0;
        sis_snd_timer = -1;
        sis_288f8();
        assert(n_cue == 1);
        assert(cue[0] == 0x61);
    }

    printf("test_sndcue: ok\n");
    return 0;
}
