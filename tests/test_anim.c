/* Host groups for $25FC2, the animation script stepper.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "anim.h"
#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "setup.h"
#include "sndcue.h"
#include "display_mob.h"
#include "romcall.h"

/* THE SCRIPTS LIVE IN THE IMAGE at the addresses the map gives them,
 * because the routine compares a record's pointer against two of those
 * addresses and reads a terminator through it. The fixture writes the
 * terminators, so a group decides where each script ends. */
#define IMAGE_LEN 0x22000
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

static int n_158ac;
static int32_t snd_arg;

/* $158AC ANSWERS NOW, and the answer is what $117B2's coin
 * path branches on. Nothing in this file reads it, so the
 * stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t which)
{
    snd_arg = which;
    n_158ac++;
    return 0;
}

static int n_15884;

/* NOW A PORT RATHER THAN A ROM CALL, so this stub stands in for
 * sndcue.c: linking it here would drag $158AC's shim in to count two
 * cues the group does not look at. */
void sis_15884(void)
{
    n_15884++;
}

#define MAX_CALLS 4
static int n_18f46;
static int32_t rm_type[MAX_CALLS];
static int32_t rm_index[MAX_CALLS];

/* A PORT NOW, STILL STUBBED, as sis_15884 above it: display_mob.c is
 * not linked here. */
void sis_mob_remove(int32_t type, int32_t index)
{
    assert(n_18f46 < MAX_CALLS);
    rm_type[n_18f46] = type;
    rm_index[n_18f46] = index;
    n_18f46++;
}

static int n_rspawn;
static int32_t sub_op[MAX_CALLS];
static uint32_t sub_rec[MAX_CALLS];

/* cppcheck-suppress constParameterPointer */
void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    assert(n_rspawn < MAX_CALLS);
    sub_op[n_rspawn] = subop;
    sub_rec[n_rspawn] = SIS_OFF(rec);
    n_rspawn++;
}

static void wr32(uint32_t at, uint32_t v)
{
    image[at] = (uint8_t)(v >> 24);
    image[at + 1] = (uint8_t)(v >> 16);
    image[at + 2] = (uint8_t)(v >> 8);
    image[at + 3] = (uint8_t)v;
}

/* A record of this shape that is NOT one of the two slots, so a group
 * can tell the slot-only arms from the rest. sis_marbrec is the wrong
 * kind, so this is a record of its own. */
static struct sis_player_rec other;

static void reset(void)
{
    memset(image, 0, sizeof image);
    memset(sis_slots, 0, sizeof sis_slots);
    memset(&other, 0, sizeof other);
    sis_host_image = image;
    /* Every long in all three scripts a live frame unless a group says
     * otherwise, so a terminator a group writes is the only one. */
    memset(&image[SIS_ANIM_LONG_ADDR], 0x11, 0x100);
    n_158ac = 0;
    n_15884 = 0;
    n_18f46 = 0;
    n_rspawn = 0;
    snd_arg = -1;
}

int main(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* ---- A: the tick ------------------------------------------------ */
    {
        /* A1: A RATE OF 3 HOLDS A FRAME FOR THREE CALLS. The step fires
         * when the rate is no longer greater than the tick, so the
         * third call is the one that moves. */
        reset();
        r->mode = 0;
        r->anim_rate = 3;
        r->script_5A = SIS_ANIM_LONG_ADDR;

        sis_anim_step(r);
        assert(r->anim_tick == 1);
        assert(r->script_5A == SIS_ANIM_LONG_ADDR);

        sis_anim_step(r);
        assert(r->anim_tick == 2);
        assert(r->script_5A == SIS_ANIM_LONG_ADDR);

        sis_anim_step(r);
        assert(r->anim_tick == 0);
        assert(r->script_5A == SIS_ANIM_LONG_ADDR + 4u);

        /* A2: A RATE OF ZERO STEPS EVERY CALL, because one is already
         * not less than zero. */
        reset();
        r->mode = 0;
        r->anim_rate = 0;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        sis_anim_step(r);
        assert(r->script_5A == SIS_ANIM_LONG_ADDR + 4u);

        /* A3: A RATE OF 1 ALSO STEPS EVERY CALL. */
        reset();
        r->mode = 0;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        sis_anim_step(r);
        assert(r->anim_tick == 0);
        assert(r->script_5A == SIS_ANIM_LONG_ADDR + 4u);

        /* A4: AND THE COMPARISON IS SIGNED. A rate of $FF is -1, which
         * no tick is below, so the frame steps at once. A port reading
         * the pair unsigned holds the frame for 255 calls. */
        reset();
        r->mode = 0;
        r->anim_rate = 0xFF;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        sis_anim_step(r);
        assert(r->script_5A == SIS_ANIM_LONG_ADDR + 4u);
    }

    /* ---- B: the second pointer, before the tick --------------------- */
    {
        /* The arm wants mode 2 and a pointer strictly inside
         * sis_anim_break, past frame 9. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;   /* so the tick never steps and B sees only this */
        r->script_5A = SIS_ANIM_BREAK_ADDR + 10u * 4u;
        r->anim_aux = 0x1000;

        /* B1: it advances by four, every call, whatever the rate. */
        sis_anim_step(r);
        assert(r->anim_aux == 0x1004);
        assert(r->anim_aux_tick == 0);
        sis_anim_step(r);
        assert(r->anim_aux == 0x1008);

        /* B2: AND A COUNTER LEFT SET SKIPS ONE. Set to 1, the increment
         * makes 2, which is not 1, so nothing advances and the counter
         * is left at 2: this is the arm that makes the increment worth
         * writing. */
        r->anim_aux_tick = 1;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1008);
        assert(r->anim_aux_tick == 2);

        /* B3: FRAME 9 IS NOT PAST FRAME 9. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 9u * 4u;
        r->anim_aux = 0x1000;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1000);

        /* B4: THE BASE ITSELF IS OUTSIDE, the compare being strict. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_BREAK_ADDR;
        r->anim_aux = 0x1000;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1000);

        /* B5: AND SO IS THE TERMINATOR'S OWN ADDRESS, $80 past the
         * base, which is the last frame plus one. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 0x80u;
        r->anim_aux = 0x1000;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1000);

        /* B6: one short of it is inside. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 0x7Cu;
        r->anim_aux = 0x1000;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1004);

        /* B8: AND A POINTER FAR BELOW THE BASE IS OUTSIDE, which is
         * the only thing the low bound does. Below the base the
         * subtraction wraps, and the ROM shifts the wrapped long RIGHT
         * LOGICALLY and then reads the low word as signed, so some
         * pointers below the base read a frame number that is both
         * positive and past 9. $FDA is one: the base less $20004,
         * whose difference shifts to $3FFF7FFF, whose low word is
         * 32767.
         *
         * WITHOUT THIS THE LOW BOUND DOES NOTHING. Deleting the
         * compare outright passed every other group here, because
         * every pointer they try that is at or below the base reads a
         * frame number of zero or a negative one and the frame test
         * shuts the arm anyway. Changing the compare from > to >= is
         * still equivalent and always will be: the one value the two
         * spellings disagree on is the base itself, where the frame
         * number is zero. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;
        r->script_5A = 0xFDAu;
        r->anim_aux = 0x1000;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1000);

        /* B7: ANOTHER MODE DOES NOT GET IT, however good the pointer. */
        reset();
        r->mode = 1;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 10u * 4u;
        r->anim_aux = 0x1000;
        sis_anim_step(r);
        assert(r->anim_aux == 0x1000);
    }

    /* ---- C: arriving at frame 9 -------------------------------------- */
    {
        /* C1: the step that LANDS on frame 9 arms the second pointer
         * and fires the sound. */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 8u * 4u;
        r->anim_aux_tick = 7;

        sis_anim_step(r);

        assert(r->script_5A == SIS_ANIM_BREAK_ADDR + 9u * 4u);
        assert(r->anim_aux == SIS_ANIM_AUX_ADDR);
        assert(r->anim_aux_tick == 0);
        assert(r->effect_on == 1);
        assert(n_158ac == 1);
        assert(snd_arg == 0x5F);

        /* C2: THE STEP THAT LEAVES FRAME 9 DOES NOT. Landing on 10 is
         * not landing on 9, so a port testing `>=` arms it twice. */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 9u * 4u;
        sis_anim_step(r);
        assert(r->script_5A == SIS_ANIM_BREAK_ADDR + 10u * 4u);
        assert(r->anim_aux != SIS_ANIM_AUX_ADDR);
        assert(n_158ac == 0);

        /* C3: AND A HELD FRAME DOES NOT ARM IT EITHER, the test being
         * after the step and not instead of it. */
        reset();
        r->mode = 2;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 9u * 4u;
        sis_anim_step(r);
        assert(n_158ac == 0);

        /* C4: another mode landing on frame 9 gets nothing. */
        reset();
        r->mode = 5;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_BREAK_ADDR + 8u * 4u;
        sis_anim_step(r);
        assert(n_158ac == 0);
        assert(r->effect_on == 0);
    }

    /* ---- D: the end of a script, modes 1 and 5 ----------------------- */
    {
        static const uint8_t modes[] = {1, 5};
        unsigned k;

        for (k = 0; k < 2; k++) {
            /* D1: +$56 past 6 takes the long script. */
            reset();
            r->mode = modes[k];
            r->anim_rate = 1;
            r->drag = 7;
            r->script_5A = SIS_ANIM_LONG_ADDR;
            wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

            sis_anim_step(r);

            assert(r->script_5A == SIS_ANIM_LONG_ADDR);
            assert(r->anim_rate == 2);
            assert(r->anim_tick == 0);
            /* AND NOTHING ELSE HAPPENS: the record keeps running. */
            assert(n_rspawn == 0);
            assert(n_15884 == 0);
            assert(n_18f46 == 0);

            /* D2: SIX IS NOT PAST SIX, so it takes the short one. */
            reset();
            r->mode = modes[k];
            r->anim_rate = 1;
            r->drag = 6;
            r->script_5A = SIS_ANIM_LONG_ADDR;
            wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);
            sis_anim_step(r);
            assert(r->script_5A == SIS_ANIM_SHORT_ADDR);

            /* D3: AND THE TEST IS SIGNED. $FF is -1, which is not past
             * 6, so it takes the short script too. */
            reset();
            r->mode = modes[k];
            r->anim_rate = 1;
            r->drag = 0xFF;
            r->script_5A = SIS_ANIM_LONG_ADDR;
            wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);
            sis_anim_step(r);
            assert(r->script_5A == SIS_ANIM_SHORT_ADDR);
        }
    }

    /* ---- E: the end of a script, mode 2's three stages ---------------- */
    {
        /* E1: STAGE 0 ARMS THE SHORT SCRIPT AND BECOMES STAGE 1. */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->drag = 0;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

        sis_anim_step(r);

        assert(r->script_5A == SIS_ANIM_SHORT_ADDR);
        assert(r->anim_rate == 2);
        assert(r->anim_tick == 0);
        assert(r->drag == 1);
        assert(n_rspawn == 0);
        assert(n_15884 == 0);

        /* E2: STAGE 1 CALLS $15884 AND THEN SUB-OP 2, in that order,
         * and leaves the stage alone. */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->drag = 1;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

        sis_anim_step(r);

        assert(n_15884 == 1);
        assert(n_rspawn == 1);
        assert(sub_op[0] == 2);
        assert(sub_rec[0] == SIS_OFF(r));
        assert(r->drag == 1);
        /* AND IT DOES NOT GO ON to the third stage's work. */
        assert(r->effect_on == 0);
        assert(n_18f46 == 0);

        /* E3: STAGE 2 WITH A STATUS OF 2 ends the record: it clears the
         * effect flag and the status, clears the orientation word
         * because this is a slot, and tells the display list type 1. */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->drag = 2;
        r->status = 2;
        r->index = 0x9C;
        r->effect_on = 1;
        r->ori[0].code = 0x1234;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

        sis_anim_step(r);

        assert(r->effect_on == 0);
        assert(r->ori[0].code == 0);
        assert(r->status == 0);
        assert(n_18f46 == 1);
        assert(rm_type[0] == 1);
        /* THE INDEX IS SIGN EXTENDED FROM A BYTE: $9C is -100. */
        assert(rm_index[0] == -100);
        assert(n_rspawn == 0);

        /* E4: STAGE 2 WITH ANY OTHER STATUS takes sub-op 4 instead, and
         * still clears the effect flag and the orientation word. */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->drag = 2;
        r->status = 1;
        r->effect_on = 1;
        r->ori[0].code = 0x1234;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

        sis_anim_step(r);

        assert(r->effect_on == 0);
        assert(r->ori[0].code == 0);
        assert(r->status == 1);
        assert(r->countdown == 0x65);
        assert(n_rspawn == 1);
        assert(sub_op[0] == 4);
        assert(n_18f46 == 0);

        /* E5: AND A STAGE PAST 2 IS STILL THE THIRD ARM, the test being
         * "not 0 and not 1" rather than "exactly 2". */
        reset();
        r->mode = 2;
        r->anim_rate = 1;
        r->drag = 9;
        r->status = 2;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);
        sis_anim_step(r);
        assert(n_18f46 == 1);
    }

    /* ---- F: slot or not ----------------------------------------------- */
    {
        /* F1: A RECORD THAT IS NOT A SLOT keeps its orientation word and
         * is type 2 to the display list. */
        reset();
        other.mode = 2;
        other.anim_rate = 1;
        other.drag = 2;
        other.status = 2;
        other.index = 3;
        other.ori[0].code = 0x1234;
        other.script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

        sis_anim_step(&other);

        assert(other.ori[0].code == 0x1234);
        assert(n_18f46 == 1);
        assert(rm_type[0] == 2);
        assert(rm_index[0] == 3);

        /* F2: AND THE SECOND SLOT IS A SLOT. A port comparing against
         * one of the two gets this wrong and nothing else. */
        reset();
        sis_slots[1].mode = 2;
        sis_slots[1].anim_rate = 1;
        sis_slots[1].drag = 2;
        sis_slots[1].status = 2;
        sis_slots[1].ori[0].code = 0x1234;
        sis_slots[1].script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

        sis_anim_step(&sis_slots[1]);

        assert(sis_slots[1].ori[0].code == 0);
        assert(rm_type[0] == 1);
    }

    /* ---- G: any other mode -------------------------------------------- */
    {
        static const uint8_t modes[] = {0, 3, 4, 6, 0x20};
        unsigned k;

        for (k = 0; k < sizeof modes / sizeof modes[0]; k++) {
            reset();
            r->mode = modes[k];
            r->anim_rate = 1;
            r->drag = 2;
            r->status = 2;
            r->script_5A = SIS_ANIM_LONG_ADDR;
            wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);

            sis_anim_step(r);

            /* IT NEVER REACHES THE STATUS ARM: $65 and sub-op 4 for
             * every mode outside 1, 5 and 2, whatever the status says. */
            assert(r->countdown == 0x65);
            assert(n_rspawn == 1);
            assert(sub_op[0] == 4);
            assert(n_18f46 == 0);
            assert(r->status == 2);
        }
    }

    /* ---- H: the terminator -------------------------------------------- */
    {
        /* H1: ONLY ALL ONES ENDS A SCRIPT. */
        reset();
        r->mode = 0;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFEu);
        sis_anim_step(r);
        assert(n_rspawn == 0);

        /* H2: and zero does not. */
        reset();
        r->mode = 0;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0);
        sis_anim_step(r);
        assert(n_rspawn == 0);

        /* H3: THE TERMINATOR IS READ AT THE NEW POINTER, not the old
         * one. With the terminator where the record started, the step
         * moves off it and the script does not end. */
        reset();
        r->mode = 0;
        r->anim_rate = 1;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR, 0xFFFFFFFFu);
        sis_anim_step(r);
        assert(n_rspawn == 0);

        /* H4: AND A HELD FRAME NEVER LOOKS. */
        reset();
        r->mode = 0;
        r->anim_rate = 100;
        r->script_5A = SIS_ANIM_LONG_ADDR;
        wr32(SIS_ANIM_LONG_ADDR + 4u, 0xFFFFFFFFu);
        sis_anim_step(r);
        assert(n_rspawn == 0);
    }

    printf("test_anim: ok\n");
    return 0;
}
