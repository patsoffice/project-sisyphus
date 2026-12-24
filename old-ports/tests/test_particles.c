/* Host tests for src/particles.c: the ring and the trail.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * NO STAGED IMAGE FOR THE RECORD, AND THAT IS THE POINT. These tests
 * used to allocate 127 KB of .bss, point sis_host_image at it and poke
 * bytes at +0x57, +0x1C and +0x1E, which is the record format written
 * out twice: once in src/records.h and again here, where nothing checks
 * it. The routines take `struct sis_player_rec *` now, so a test says
 * `rec.countdown = 0x20` and the compiler is the thing that knows where
 * that byte goes. Rename a field or move it and this file stops
 * building; before, it would have kept passing while testing the wrong
 * offset.
 *
 * The offset pairs are sis_partoffs, transcribed into an array we
 * compile, so they need no staging either. They are signed bytes, so no
 * byte order arises.
 *
 * ONE SMALL IMAGE SURVIVES, for the trail only. It chases a slot whose
 * ADDRESS it reads out of a table, so that address has to resolve
 * through SIS_AT and something must be behind it; 512 bytes is enough
 * for the one record it reaches, where the old array spanned to $1EF42
 * to cover a table that is now ours.
 *
 * WHAT THE RING VECTORS CHECK, AND WHAT THEY DO NOT. The expected
 * triples are this port's arithmetic written out, so they are a
 * regression fence. What pins that arithmetic against the cartridge is
 * tests/phosphor/diff_13ade.rhai, which computes its own triples from
 * the ROM's table at $1EDA2.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "memmap.h"
#include "particles.h"
#include "records.h"

static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
}

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24);
    p[off + 1u] = (uint8_t)(v >> 16);
    p[off + 2u] = (uint8_t)(v >> 8);
    p[off + 3u] = (uint8_t)v;
}

int main(void)
{
    unsigned int k;

    {
        /* Particle ring. The CROSSED arrays are what the ids decide:
         * the first four accepted particles go to desc[] and the rest
         * to sight[], which is the reverse of the order they appear in.
         * The field names in sight[] belong to its other tenant, so a
         * tag is read back out of `.value` and the coordinates out of
         * `.row` and `.height`: see sis_ring_step for why. */
        struct sis_player_rec rec;
        int r;

        memset(&rec, 0, sizeof rec);
        rec.countdown = 0x20;
        rec.scr_x = 0x50;
        rec.scr_y = 0x50;
        r = sis_ring_step(&rec);
        check(rec.countdown == 0x1F, "13ade the count steps down");
        check(r == 0, "13ade and the answer is 0 while it remains");
        check(rec.unk_1C == 1, "13ade the ready flag sets");
        check(rec.anchor_x == 0x0A, "13ade the angle advances by ten");

        /* THE RING IS A RING, and these vectors could not fail before
         * sis_sine became our own array: the staged image read as zero,
         * so the fold returned zeros, every particle landed on the
         * position and all eight crossed. The quadrant fold, the radius
         * scaling and the bounds test were none of them exercised.
         *
         * The eight steps advance $32 of 402 each, which crosses ALL
         * FOUR of ring_fold's arms, and a radius of $10 puts them about
         * ($50,$50). Step 7 lands at an x of -10, outside the -8 bound,
         * so it is rejected: that is why sight[] takes three and not
         * four, and it is the bounds test deciding something. */
        {
            /* THE NUDGES ARE IN THESE NUMBERS NOW, and they were not
             * before. The old fixture never staged the offset table, so
             * every pair read as zero out of the image and these
             * triples were the ring without its scatter - a table of
             * eight hand-placed pairs that no assertion could reach.
             * Each value below differs from the old one by exactly its
             * pair: particle 0 by (-3,0), particle 3 by (-1,+9).
             *
             * ZEROING THE ARRAY FAILS 13 OF THESE 14 COORDINATES, and
             * the fourteenth is not a gap in the check: particle 0's
             * own y nudge IS zero, so that one row cannot move and no
             * edit to the table would make it. Measured, not assumed. */
            static const struct {
                uint16_t tag;
                uint16_t x;
                uint16_t y;
            } ring[] = {
                { 0x10B,  24,  76 },
                { 0x10C,  95,  69 },
                { 0x10D, 156,  90 },
                { 0x10E, 168, 129 },
                { 0x10F, 127, 155 },
                { 0x110,  60, 162 },
                { 0x111,   1, 141 }
            };

            for (k = 0; k < sizeof ring / sizeof ring[0]; k++) {
                uint16_t tag, x, y;

                if (k < 4u) {
                    tag = rec.desc[k].angle;
                    x = rec.desc[k].x;
                    y = rec.desc[k].y;
                } else {
                    tag = rec.sight[k - 4u].value;
                    x = rec.sight[k - 4u].row;
                    y = rec.sight[k - 4u].height;
                }
                check(tag == ring[k].tag,
                      "13ade the accepted particle carries its tag");
                check(x == ring[k].x,
                      "13ade x is the position plus the folded cosine");
                check(y == ring[k].y,
                      "13ade y is the position plus the folded sine");
            }
            /* The eighth step was rejected, so the fourth slot of
             * sight[] keeps the zero the entry walk left. */
            check(rec.sight[3].value == 0,
                  "13ade the out-of-bounds particle writes nothing");
        }

        /* The three request values reseed rather than count. */
        memset(&rec, 0, sizeof rec);
        rec.countdown = SIS_PARTICLE_REQ_LONG;
        (void)sis_ring_step(&rec);
        check(rec.countdown == 0x2F, "13ade the long code reseeds to $30");

        memset(&rec, 0, sizeof rec);
        rec.countdown = SIS_PARTICLE_REQ_SHORT;
        (void)sis_ring_step(&rec);
        check(rec.countdown == 0x17, "13ade the short code reseeds to $18");

        memset(&rec, 0, sizeof rec);
        rec.countdown = SIS_PARTICLE_REQ_MID;
        (void)sis_ring_step(&rec);
        check(rec.countdown == 0x23, "13ade the mid code reseeds to $24");

        /* Mode $0B runs the spread backwards: it becomes $24 less the
         * count, so a countdown of $20 gives 4 rather than 32 and the
         * ring opens out instead of closing.
         *
         * BOTH COORDINATES, BECAUSE y ALONE NEARLY CANCELS. With the
         * inversion the spread contributes 4 and the scaled pair
         * subtracts 4, so y lands on $50, the position itself, and an
         * assertion on y that happened to read $50 would look like a
         * passing test of nothing. Drop the inversion and the first
         * particle moves to ($1B,$4C) against ($4A,$50) - x is the
         * witness that actually separates them. */
        memset(&rec, 0, sizeof rec);
        rec.countdown = 0x20;
        rec.h.mode = 0x0B;
        rec.scr_x = 0x50;
        rec.scr_y = 0x50;
        (void)sis_ring_step(&rec);
        check(rec.desc[0].x == 0x47, "13ade mode $0B inverts the count, in x");
        check(rec.desc[0].y == 0x50, "13ade mode $0B inverts the count, in y");

        /* The answer is the count reaching zero. */
        memset(&rec, 0, sizeof rec);
        rec.countdown = 1;
        rec.scr_x = 0x50;
        rec.scr_y = 0x50;
        r = sis_ring_step(&rec);
        check(r == 1, "13ade the answer is 1 when the count runs out");
    }

    {
        /* Particle trail. The source and destination are made equal, so
         * every interpolated particle lands on the same point and the
         * segments drop out, leaving the phase gate and the crossed
         * arrays as the things under test.
         *
         * The slot table is OUR OWN byte array holding one big-endian
         * long, passed straight in as the cursor the trail reads with
         * rd_be32, so the table itself needs no image. What the long
         * NAMES is an address, and that one does resolve through SIS_AT,
         * which is the whole reason a small image is still here.
         *
         * AND THAT ARGUMENT IS WHY THE TABLE IS NOT READ FROM $1F016
         * DIRECTLY. Aiming it at a local array is what keeps this
         * fixture at 512 bytes; src/particles.h records the trade from
         * the shim's side. */
#define TR_SLOT 0x100u
        static uint8_t img[0x200];
        static uint8_t ptrs[8];
        struct sis_player_rec rec;
        int n;

        put32(ptrs, 0, TR_SLOT);

        /* A count of $20 puts the phase at zero, so every particle is
         * at or before the source. */
        memset(img, 0, sizeof img);
        memset(&rec, 0, sizeof rec);
        sis_host_image = img;
        put32(img, TR_SLOT + 0x4Eu, 0x00200030u);
        rec.countdown = 0x20;
        rec.cls = 0;
        rec.scr_x = 0x20;
        rec.scr_y = 0x30;
        n = sis_trail_step(&rec, ptrs);
        check(n == 0, "13d38 the answer is 0 while the count remains");
        check(rec.countdown == 0x1F, "13d38 the count steps down");
        check(rec.unk_1C == 1, "13d38 the ready flag sets");
        for (k = 0; k < 4u; k++) {
            check(rec.desc[k].angle == (uint16_t)(0x10Bu + k),
                  "13d38 the first four go to desc[]");
            check(rec.sight[k].value == (uint16_t)(0x10Fu + k),
                  "13d38 and the last four to sight[]");
        }

        /* A count of $18 puts the phase at 8, so particle 0 is exactly
         * ON the gate and is SKIPPED while the rest are placed. The
         * first slot therefore holds particle 1, not particle 0. */
        memset(&rec, 0, sizeof rec);
        rec.countdown = 0x18;
        rec.scr_x = 0x20;
        rec.scr_y = 0x30;
        (void)sis_trail_step(&rec, ptrs);
        check(rec.desc[0].angle == 0x10Cu,
              "13d38 a phase of exactly 8 skips that particle");

        /* A count of 8 puts the phase at $18, past the gate for every
         * particle, so nothing is placed at all. */
        memset(&rec, 0, sizeof rec);
        rec.countdown = 8;
        rec.scr_x = 0x20;
        rec.scr_y = 0x30;
        (void)sis_trail_step(&rec, ptrs);
        check(rec.desc[0].angle == 0,
              "13d38 a phase past them all places nothing");

        /* The last count answers 1. */
        memset(&rec, 0, sizeof rec);
        rec.countdown = 1;
        rec.scr_x = 0x20;
        rec.scr_y = 0x30;
        n = sis_trail_step(&rec, ptrs);
        check(n == 1, "13d38 the answer is 1 when the count runs out");
    }

    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all particle tests pass\n");
    return 0;
}
