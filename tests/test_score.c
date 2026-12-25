/* Host groups for $28608, the score add.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "score.h"

/* WHY A HOST GROUP AT ALL, when the board oracle covers this routine's
 * one live path: because the shift is the body. Every call the game
 * makes carries an index of 0 or 1, so a board row cannot tell the
 * ROM's `asl.l` apart from any of the three C spellings that disagree
 * with it above 7. These groups stage the indices the game does not. */
static void reset(void)
{
    memset(sis_slots, 0, sizeof sis_slots);
    sis_score_request[0] = 0;
}

int main(void)
{
    struct sis_player_rec *p = &sis_slots[0];

    /* ---- A: the two indices the game uses --------------------------- */
    {
        reset();
        p->index = 0;
        p->score = 1000;
        sis_score_add(p, 250);

        /* A1: the amount lands on the slot's own long. */
        assert(p->score == 1250);

        /* A2: and bit 0 goes into the request byte. */
        assert(sis_score_request[0] == 0x01);
    }
    {
        reset();
        p->index = 1;
        sis_score_add(p, 6000);
        assert(p->score == 6000);
        assert(sis_score_request[0] == 0x02);
    }

    /* ---- B: the byte is ORed, not written -------------------------- */
    {
        /* Player 2 scoring after player 1 must leave player 1's request
         * standing: $2861C is `or.b`, and $28624 clears the byte itself
         * once it has uploaded. A port that assigned would drop the
         * other player's upload on every award. */
        reset();
        sis_score_request[0] = 0x01;
        p->index = 1;
        sis_score_add(p, 500);
        assert(sis_score_request[0] == 0x03);
    }

    /* ---- C: the amount is signed ----------------------------------- */
    {
        /* $2860C reads the pushed long whole and $28610 adds it, so a
         * negative award subtracts. Nothing in the game passes one
         * today; the ROM's instruction is the authority, and a port
         * that took an unsigned amount would differ only here. */
        reset();
        p->score = 1000;
        sis_score_add(p, -250);
        assert(p->score == 750);
    }

    /* ---- D: the wrap is the 68010's -------------------------------- */
    {
        /* $28610 is `add.l`, which wraps. A port that saturated or
         * promoted to a wider type would not. */
        reset();
        p->score = 0xFFFFFF00u;
        sis_score_add(p, 0x200);
        assert(p->score == 0x100u);
    }

    /* ---- E: the shift above 7, which no board row can reach --------- */
    {
        /* E1: bits 8 and up never reach the byte, because $2861C is
         * `or.b`. An index of 8 asks for nothing at all. */
        reset();
        p->index = 8;
        sis_score_add(p, 250);
        assert(p->score == 250);
        assert(sis_score_request[0] == 0);

        /* E2: and an index of 7 is the last one that does ask. The pair
         * is the boundary: a port that masked the index to three bits
         * would pass E1 by accident and fail here with $01. */
        reset();
        p->index = 7;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0x80);
    }
    {
        /* E3: A COUNT OF 32 ANSWERS ZERO on the 68010, where C's `<<`
         * is undefined. This is the group that fails if the shift is
         * written as a bare `1u << rec->index`: UBSan reports the
         * shift, and without the sanitizer the answer is whatever the
         * host's shifter does, which on x86 is `1 << 0`.
         *
         * $20 and $21 together pin that it is the WHOLE range 32 to 63
         * and not one value. */
        reset();
        p->index = 0x20;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0);

        reset();
        p->index = 0x21;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0);
    }
    {
        /* E4: AND THE COUNT IS TAKEN MODULO 64, so $40 is a shift of 0
         * and asks for bit 0 after all. This is the one case where the
         * ROM's answer is not zero and not the index's own bit, and it
         * is why the port masks with $3F before comparing with 32
         * rather than comparing the index itself. */
        reset();
        p->index = 0x40;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0x01);

        /* E5: $41 is bit 1 by the same rule. */
        reset();
        p->index = 0x41;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0x02);
    }

    /* ---- F: the second slot ---------------------------------------- */
    {
        /* The record is the argument, so crediting slot 1 must leave
         * slot 0's score alone: a port that indexed sis_slots from the
         * record's own index would pass every group above. */
        reset();
        sis_slots[0].score = 1000;
        sis_slots[1].index = 1;
        sis_score_add(&sis_slots[1], 250);
        assert(sis_slots[0].score == 1000);
        assert(sis_slots[1].score == 250);
    }

    printf("test_score: ok\n");
    return 0;
}
