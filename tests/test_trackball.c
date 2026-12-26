/* Host tests for $1AC18, the trackball delta reader.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THIS ADDS OVER diff_1ac18.rhai, AND IT IS NOT A SUPPLEMENT. The
 * differential cannot drive the trackball ports at all: $F20000 does
 * not answer a debug write, so every port reads 0 on the board and the
 * four of them are INDISTINGUISHABLE. Swapping the X and Y port offsets
 * passes all sixteen of its vectors, and so does stepping the port by 2
 * instead of 4.
 *
 * Those are exactly the two things these tests exist for. The host side
 * answers each port from sis_ball_in, so giving the four bytes four
 * different values is what pins which one reaches which field.
 */

#include <stdio.h>
#include <string.h>

#include "../src/trackball.h"
#include "../src/players.h"
#include "recmap.h"

static int failures;

static void check(const char *what, int32_t want, int32_t got)
{
    if (want != got) {
        printf("FAIL %s: want %ld got %ld\n", what, (long)want, (long)got);
        failures++;
    }
}

static void clear(void)
{
    memset(sis_slots, 0, sizeof(sis_slots[0]) * 2u);
    memset(sis_ball_in, 0, sizeof(sis_ball_in));
    sis_ball_reads = 0;
}

/* A: WHICH PORT REACHES WHICH FIELD, with four distinct values. This is
 * the group the board gate cannot have. Player 0's X comes from +$1 and
 * its Y from +$3; player 1's from +$5 and +$7. The even bytes are given
 * values too, so a port offset that lands on one of them is caught
 * rather than reading an incidental zero. */
static void group_a(void)
{
    clear();
    sis_ball_in[0] = 0xE0;   /* +$0, not read */
    sis_ball_in[1] = 0x11;   /* player 0 X */
    sis_ball_in[2] = 0xE2;   /* +$2, not read */
    sis_ball_in[3] = 0x22;   /* player 0 Y */
    sis_ball_in[4] = 0xE4;
    sis_ball_in[5] = 0x33;   /* player 1 X */
    sis_ball_in[6] = 0xE6;
    sis_ball_in[7] = 0x44;   /* player 1 Y */

    sis_trackball_sample();

    check("A slot 0 X sample from +1", 0x11, sis_slots[0].ball_px);
    check("A slot 0 Y sample from +3", 0x22, sis_slots[0].ball_py);
    check("A slot 1 X sample from +5", 0x33, sis_slots[1].ball_px);
    check("A slot 1 Y sample from +7", 0x44, sis_slots[1].ball_py);

    /* And with the previous samples all zero the deltas are the raw
     * values, read back signed. $11 and $22 are in range; $33 and $44
     * are too, since the threshold is $60. */
    check("A slot 0 X delta", 0x11, sis_slots[0].ball_dx);
    check("A slot 0 Y delta", 0x22, sis_slots[0].ball_dy);
    check("A slot 1 X delta", 0x33, sis_slots[1].ball_dx);
    check("A slot 1 Y delta", 0x44, sis_slots[1].ball_dy);
}

/* B: FOUR READS A CALL AND NO MORE. A port read is a side effect on the
 * board, and a routine that read one twice would be sampling a moving
 * counter twice in a frame. */
static void group_b(void)
{
    clear();
    sis_trackball_sample();
    check("B four port reads", 4, (int32_t)sis_ball_reads);
}

/* C: THE SECOND SLOT IS SAMPLED WHATEVER THE SLOT COUNT SAYS, which is
 * the fixed 2 at $1ACD2 and not sis_nslots. A one-player game still
 * reads the second ball. */
static void group_c(void)
{
    clear();
    sis_nslots = 1;
    sis_ball_in[5] = 0x7A;
    sis_trackball_sample();
    check("C slot 1 sampled with a count of 1", 0x7A, sis_slots[1].ball_px);
    check("C and four reads still", 4, (int32_t)sis_ball_reads);

    clear();
    sis_nslots = 0;
    sis_ball_in[5] = 0x7B;
    sis_trackball_sample();
    check("C slot 1 sampled with a count of 0", 0x7B, sis_slots[1].ball_px);
    sis_nslots = 2;
}

/* D: THE WRAP CORRECTION, both directions, as a pair that would pass if
 * the two saturation values were exchanged only if both were checked.
 * The delta's sign must DISAGREE with the stored one for the correction
 * to fire, and the replacement takes the stored delta's side. */
static void group_d(void)
{
    clear();
    /* Previous sample 0, new sample $70: delta +$70, out of range. The
     * stored delta is negative, so the signs disagree and the reading is
     * replaced by $80, the negative extreme. */
    sis_slots[0].ball_dx = -1;
    sis_ball_in[1] = 0x70;
    sis_trackball_sample();
    check("D a positive wrap becomes -128", -128, sis_slots[0].ball_dx);

    clear();
    /* And the mirror: delta -$70 against a positive stored delta. */
    sis_slots[0].ball_px = 0x70;
    sis_slots[0].ball_dx = 1;
    sis_ball_in[1] = 0x00;
    sis_trackball_sample();
    check("D a negative wrap becomes 127", 127, sis_slots[0].ball_dx);
}

/* E: AGREEING SIGNS KEEP AN OUT-OF-RANGE DELTA. The ball really is
 * moving that fast, and the correction must not fire. */
static void group_e(void)
{
    clear();
    sis_slots[0].ball_dx = 1;
    sis_ball_in[1] = 0x70;
    sis_trackball_sample();
    check("E a fast positive delta is kept", 0x70, sis_slots[0].ball_dx);

    clear();
    sis_slots[0].ball_px = 0x70;
    sis_slots[0].ball_dx = -1;
    sis_ball_in[1] = 0x00;
    sis_trackball_sample();
    check("E a fast negative delta is kept", -0x70, sis_slots[0].ball_dx);
}

/* F: THE THRESHOLD IS EXCLUSIVE AT BOTH ENDS, so $60 and -$60 are kept
 * whatever the stored delta is and $61 and -$61 are corrected. Taken
 * with a stored delta of the opposing sign, so only the range decides. */
static void group_f(void)
{
    clear();
    sis_slots[0].ball_dx = -1;
    sis_ball_in[1] = 0x60;
    sis_trackball_sample();
    check("F exactly 96 is in range", 0x60, sis_slots[0].ball_dx);

    clear();
    sis_slots[0].ball_dx = -1;
    sis_ball_in[1] = 0x61;
    sis_trackball_sample();
    check("F 97 is corrected", -128, sis_slots[0].ball_dx);

    clear();
    sis_slots[0].ball_px = 0x60;
    sis_slots[0].ball_dx = 1;
    sis_ball_in[1] = 0x00;
    sis_trackball_sample();
    check("F exactly -96 is in range", -0x60, sis_slots[0].ball_dx);

    clear();
    sis_slots[0].ball_px = 0x61;
    sis_slots[0].ball_dx = 1;
    sis_ball_in[1] = 0x00;
    sis_trackball_sample();
    check("F -97 is corrected", 127, sis_slots[0].ball_dx);
}

/* G: THE SAMPLE IS STORED WHETHER OR NOT THE DELTA IS CORRECTED. $1AC46
 * writes it before the range test, so a corrected reading still leaves
 * the raw value behind for the next frame to subtract. */
static void group_g(void)
{
    clear();
    sis_slots[0].ball_dx = -1;
    sis_ball_in[1] = 0x70;
    sis_trackball_sample();
    check("G the raw sample survives a correction", 0x70, sis_slots[0].ball_px);
    check("G and the delta was corrected", -128, sis_slots[0].ball_dx);
}

/* H: NOTHING ELSE IN THE RECORD IS TOUCHED. The four bytes sit between
 * score_acc and rose_phase, both of which have other owners. */
static void group_h(void)
{
    clear();
    sis_slots[0].score_acc = 0x5A5A;
    sis_slots[0].rose_phase = 0x3C;
    sis_slots[1].score_acc = 0xA5A5;
    sis_ball_in[1] = 0x10;
    sis_trackball_sample();
    check("H score_acc untouched", 0x5A5A, sis_slots[0].score_acc);
    check("H rose_phase untouched", 0x3C, sis_slots[0].rose_phase);
    check("H slot 1 score_acc untouched", (int32_t)0xA5A5,
          (int32_t)sis_slots[1].score_acc);
}

int main(void)
{
    group_a();
    group_b();
    group_c();
    group_d();
    group_e();
    group_f();
    group_g();
    group_h();

    if (failures != 0) {
        printf("test_trackball: %d failures\n", failures);
        return 1;
    }
    printf("test_trackball: ok\n");
    return 0;
}
