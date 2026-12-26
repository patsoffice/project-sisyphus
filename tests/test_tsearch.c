/* Host tests for $1ABD4, the terrain class search.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THIS ADDS OVER diff_1abd4.rhai. The differential stages tables
 * in board RAM and plants calls, so a vector costs a whole emulated
 * call: eighteen is what it can afford. These are the sweeps - every
 * index of several tables, which is the only way to show that the
 * power-of-two walk reaches ALL of them rather than the handful a
 * vector picked.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/tsearch.h"
#include "recmap.h"

static int failures;

static void check(const char *what, int32_t want, int32_t got)
{
    if (want != got) {
        printf("FAIL %s: want %ld got %ld\n", what, (long)want, (long)got);
        failures++;
    }
}

/* The bounds the ROM reads as two absolute longs. On the host they are
 * an array of two pointers, so a test points them at its own table. */
static void bind(const uint16_t *tab, int n)
{
    sis_tsearch_bounds[0] = tab;
    sis_tsearch_bounds[1] = tab + (n - 1);
}

/* A: EVERY INDEX OF A FULL TABLE, which is what shows the walk reaches
 * all of them. A step that starts too small cannot reach past 511 and
 * would hang here rather than answer wrongly, so this group is also
 * the one that would never return if the start were wrong. */
static void group_a(void)
{
    static uint16_t tab[1024];
    int i;

    for (i = 0; i < 1024; i++) {
        tab[i] = (uint16_t)i;
    }
    bind(tab, 1024);

    for (i = 0; i < 1024; i++) {
        const int32_t got = sis_tsearch(i);

        if (got != i) {
            printf("FAIL A index %d answered %ld\n", i, (long)got);
            failures++;
            return;
        }
    }
    check("A all 1024 indices", 0, failures);
}

/* B: A TABLE THAT IS NOT A POWER OF TWO, swept the same way. The
 * clamping is the only thing making these work, and a sweep reaches
 * the indices a handful of vectors miss. */
static void group_b(void)
{
    static uint16_t tab[300];
    int i;
    int bad = 0;

    for (i = 0; i < 300; i++) {
        tab[i] = (uint16_t)i;
    }
    bind(tab, 300);

    for (i = 0; i < 300; i++) {
        if (sis_tsearch(i) != i) {
            bad++;
        }
    }
    check("B all 300 indices of an odd-sized table", 0, bad);
}

/* C: AND AT EVERY SIZE, not just two of them. A clamp that is off by
 * one entry works on most sizes and fails on particular ones, which a
 * fixed pair of tables cannot see. */
static void group_c(void)
{
    static uint16_t tab[64];
    int n;
    int bad = 0;

    for (n = 1; n <= 64; n++) {
        int i;

        for (i = 0; i < n; i++) {
            tab[i] = (uint16_t)(i * 7);
        }
        bind(tab, n);

        for (i = 0; i < n; i++) {
            if (sis_tsearch(i * 7) != i) {
                bad++;
            }
        }
    }
    check("C every size from 1 to 64", 0, bad);
}

/* D: THE UNSIGNED ORDER, swept across the $8000 boundary. A signed
 * comparison walks the wrong way for every entry above it, so this
 * answers nothing right rather than being a boundary case. */
static void group_d(void)
{
    static uint16_t tab[512];
    int i;
    int bad = 0;

    for (i = 0; i < 512; i++) {
        tab[i] = (uint16_t)(0x7E00 + i * 8);
    }
    bind(tab, 512);

    for (i = 0; i < 512; i++) {
        if (sis_tsearch(0x7E00 + i * 8) != i) {
            bad++;
        }
    }
    check("D 512 entries across 8000", 0, bad);
}

/* E: ONLY THE LOW WORD OF THE KEY IS COMPARED. The ROM reads a long
 * and compares a word, so a caller with rubbish in the high half finds
 * the same entry; a port taking the whole long finds nothing and does
 * not return. */
static void group_e(void)
{
    static uint16_t tab[256];
    int i;
    int bad = 0;

    for (i = 0; i < 256; i++) {
        tab[i] = (uint16_t)(i * 3);
    }
    bind(tab, 256);

    for (i = 0; i < 256; i++) {
        if (sis_tsearch((int32_t)(0x12340000 | (uint32_t)(i * 3))) != i) {
            bad++;
        }
    }
    check("E the high half is ignored at every index", 0, bad);
}

/* F: A SINGLE-ENTRY TABLE, where the two bounds are the same cell.
 * $1A470 computes the far end from an entry count, so a count of one
 * is a table this shape; the cursor starts on the only answer and the
 * clamps never run. */
static void group_f(void)
{
    static const uint16_t tab[1] = { 0x4321 };

    bind(tab, 1);
    check("F a one-entry table answers 0", 0, sis_tsearch(0x4321));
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
        printf("test_tsearch: %d failures\n", failures);
        return 1;
    }
    printf("test_tsearch: ok\n");
    return 0;
}
