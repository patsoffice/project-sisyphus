/* Host tests for $28C38, the bonus countdown's tick.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THIS ADDS OVER diff_28c38.rhai. The differential pins one tick
 * against the ROM at every boundary; it cannot afford sixty planted
 * calls a vector, so what it cannot check is the thing the routine
 * exists to do: that sixty calls move the word by exactly one. These
 * are the runs, and the arithmetic they rest on is the differential's.
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/countdown.h"

static int failures;

static void check(const char *what, int32_t want, int32_t got)
{
    if (want != got) {
        printf("FAIL %s: want %ld got %ld\n", what, (long)want, (long)got);
        failures++;
    }
}

/* A fresh timer the way setup.c seeds one, minus the stop: nine tenths
 * and five sixths, which is what $25AF4 and a started clock hold. */
static struct sis_timer fresh(int16_t secs)
{
    struct sis_timer t;

    memset(&t, 0, sizeof(t));
    t.secs = secs;
    t.tenths = 9;
    t.sixths = 5;
    t.res_3 = 0x5A;
    t.res_5 = 0x5A;
    return t;
}

/* A: SIXTY CALLS IS ONE SECOND, which is the whole point of the three
 * stages and the one claim no single-tick vector can reach. Six times
 * ten, with the reloads being 5 and 9 rather than 6 and 10: an
 * off-by-one in either stage puts this at 50 or 54 or 66 calls and
 * runs the bonus clock at the wrong speed. */
static void group_a(void)
{
    struct sis_timer t = fresh(100);
    int calls = 0;
    int32_t r = 0;

    while (r == 0) {
        r = sis_timer_tick(&t);
        calls++;
        assert(calls < 1000);
    }

    check("A sixty calls to the second", 60, calls);
    check("A and the word moved by one", 99, t.secs);
    check("A and it answered 2", 2, r);
    check("A tenths reloaded", 9, t.tenths);
    check("A sixths reloaded", 5, t.sixths);
}

/* B: AND IT STAYS SIXTY. One second could be sixty by accident if the
 * stages reloaded wrong in opposite directions; ten seconds cannot. */
static void group_b(void)
{
    struct sis_timer t = fresh(10);
    int calls = 0;
    int seconds = 0;

    while (seconds < 10) {
        const int32_t r = sis_timer_tick(&t);

        calls++;
        if ((r & 2) != 0) {
            seconds++;
        }
        assert(calls < 10000);
    }

    check("B ten seconds is six hundred calls", 600, calls);
    check("B and the word is at zero", 0, t.secs);
}

/* C: THE EXPIRING TICK IS THE SIXTY-FIRST SECOND'S, not the last one
 * that reads zero. A clock seeded with 1 answers 2 at its first second
 * and 3 at its second, and the caller that stops the clock is reading
 * bit 0 of the second. */
static void group_c(void)
{
    struct sis_timer t = fresh(1);
    int32_t first = 0;
    int32_t second = 0;
    int i;

    for (i = 0; i < 60; i++) {
        first = sis_timer_tick(&t);
    }
    check("C the first second answers 2", 2, first);
    check("C and the word reads zero", 0, t.secs);

    for (i = 0; i < 60; i++) {
        second = sis_timer_tick(&t);
    }
    check("C the next second answers 3", 3, second);
    check("C and the word reads -1", -1, t.secs);
}

/* D: A STOPPED CLOCK NEVER MOVES, however long it is ticked. $28C3E
 * tests the sentinel before anything is decremented, so this is not a
 * clock that would run again after 255 calls. */
static void group_d(void)
{
    struct sis_timer t = fresh(100);
    int i;

    t.sixths = -1;
    for (i = 0; i < 1000; i++) {
        check("D a stopped clock answers 0", 0, sis_timer_tick(&t));
    }
    check("D and the seconds word is untouched", 100, t.secs);
    check("D and the tenths byte", 9, t.tenths);
    check("D and the sentinel itself", -1, t.sixths);
}

/* E: THE RESERVED BYTES SURVIVE A THOUSAND TICKS. +$3 is the player
 * record's unk_6D, which $137F2 owns; a port that wrote through it
 * would corrupt a field with a different owner, and a single tick is
 * too few to catch a write that only happens on a carry. */
static void group_e(void)
{
    struct sis_timer t = fresh(100);
    int i;

    for (i = 0; i < 1000; i++) {
        (void)sis_timer_tick(&t);
    }
    check("E +$3 survives", 0x5A, t.res_3);
    check("E +$5 survives", 0x5A, t.res_5);
    check("E and sixteen seconds elapsed", 100 - 16, t.secs);
}

/* F: A NEGATIVE SECONDS WORD KEEPS COUNTING, because $28C6A tests for
 * equality with -1 and not for a sign. Nothing in the game reaches
 * this, since $28A96 stops the clock on the tick that expires it, but
 * a port that wrote `< 0` would answer 3 forever here and the caller
 * would re-run its expiry work every second. */
static void group_f(void)
{
    struct sis_timer t = fresh(-2);
    int i;
    int32_t r = 0;

    for (i = 0; i < 60; i++) {
        r = sis_timer_tick(&t);
    }
    check("F -2 steps to -3", -3, t.secs);
    check("F and that is not expiry", 2, r);
}

int main(void)
{
    group_a();
    group_b();
    group_c();
    group_d();
    group_e();
    group_f();

    if (failures != 0) {
        printf("test_countdown: %d failures\n", failures);
        return 1;
    }
    printf("test_countdown: ok\n");
    return 0;
}
