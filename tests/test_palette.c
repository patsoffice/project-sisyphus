/* Host group for $26B66, the palette-queue push.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE CURSOR IS AN ADDRESS, SO THIS TEST IS AN IMAGE. The cell holds a
 * pointer into its own four bytes and the port follows it through the
 * membus, so the only way to stage a cursor is to put a real address in
 * the cell and give the image somewhere for that address to land. That
 * is the same thing diff_26b66.rhai does to the board, which is why the
 * two read the same values.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "membus.h"
#include "memmap.h"
#include "palette.h"
#include "recmap.h" /* the cycle's two counters, as typed variables */

/* THE IMAGE REACHES COLOR RAM, which it did not need to while
 * $26B88's destinations were staged by hand. They come from the
 * carried sis_dsttab now, so they are the real $B002C2 and up and the
 * drain writes there: a short image segfaults instead of asserting.
 * Sized and allocated the way tests/test_attract.c does it. */
#define IMAGE_LEN (SIS_PALETTE_ADDR + SIS_PALETTE_LEN)
#define FLOOR (SIS_DISPQ_ADDR + 4u)
#define CAP (SIS_DISPQ_ADDR + 7u)

static uint8_t *image;

/* Stage a cursor and clear the queue, then push one value. */
static void push(uint32_t cursor, int16_t set)
{
    memset(&image[SIS_DISPQ_ADDR], 0, 24);
    at_put32(SIS_DISPQ_ADDR, cursor);
    sis_palette_push(set);
}

int main(void)
{
    image = calloc(1, IMAGE_LEN);
    assert(image != NULL);
    sis_host_image = image;

    /* A: A CURSOR INSIDE THE QUEUE WRITES THERE AND ADVANCES ONE. */
    push(FLOOR, 0x11);
    assert(at_b(FLOOR) == 0x11u);
    assert(at_u32(SIS_DISPQ_ADDR) == FLOOR + 1u);

    push(FLOOR + 1u, 0x22);
    assert(at_b(FLOOR + 1u) == 0x22u);
    assert(at_u32(SIS_DISPQ_ADDR) == FLOOR + 2u);

    /* B: THE LAST CELL BEFORE THE CAP STILL ADVANCES TO IT. */
    push(FLOOR + 2u, 0x33);
    assert(at_b(FLOOR + 2u) == 0x33u);
    assert(at_u32(SIS_DISPQ_ADDR) == CAP);

    /* C: AT THE CAP THE WRITE HAPPENS AND THE CURSOR HOLDS. This is the
     * push whose byte nothing ever reads: $26B88 pops the byte BELOW the
     * cursor, so a cursor parked at the cap never yields $40040F. */
    push(CAP, 0x44);
    assert(at_b(CAP) == 0x44u);
    assert(at_u32(SIS_DISPQ_ADDR) == CAP);

    /* D: PAST THE CAP, THE CURSOR IS PULLED BACK TO IT, and the byte
     * still lands where the cursor pointed. */
    push(CAP + 1u, 0x55);
    assert(at_b(CAP + 1u) == 0x55u);
    assert(at_u32(SIS_DISPQ_ADDR) == CAP);

    /* E: THE CLAMP IS AN UPPER BOUND ONLY. A cursor below the queue
     * advances normally rather than being pushed up to the floor.
     * $400404 is below the cursor long itself, so the write does not
     * tread on the pointer it came from. */
    push(SIS_DISPQ_ADDR - 4u, 0x66);
    assert(at_b(SIS_DISPQ_ADDR - 4u) == 0x66u);
    assert(at_u32(SIS_DISPQ_ADDR) == SIS_DISPQ_ADDR - 3u);

    /* F: THE ARGUMENT IS A WORD AND ONLY ITS LOW BYTE IS STORED. The ROM
     * reads `move.w (0x6,SP)` and then stores `move.b`, so $1234 leaves
     * $34 behind and nothing at all above it. */
    push(FLOOR, 0x1234);
    assert(at_b(FLOOR) == 0x34u);
    assert(at_b(FLOOR + 1u) == 0x00u);
    assert(at_u32(SIS_DISPQ_ADDR) == FLOOR + 1u);

    /* G: AND A HIGH BYTE GOES THROUGH WHOLE, which is what keeps F from
     * passing on a port that masked the value rather than truncating
     * it. */
    push(FLOOR, (int16_t)0x00FF);
    assert(at_b(FLOOR) == 0xFFu);
    assert(at_u32(SIS_DISPQ_ADDR) == FLOOR + 1u);

    /* H: THE QUEUE FILLS THREE DEEP AND THEN SATURATES, which is the
     * sequence the game actually produces: four pushes from an empty
     * queue leave the cursor at the cap with the fourth byte in the cell
     * the drain cannot reach.
     *
     * THE FIFTH PUSH OVERWRITES THE FOURTH, so the byte at the cap is
     * the LAST thing pushed and the three below it are the first three.
     * A port that grew the queue instead would leave $11 $22 $33 $44 and
     * a cursor past the cap. */
    memset(&image[SIS_DISPQ_ADDR], 0, 24);
    at_put32(SIS_DISPQ_ADDR, FLOOR);
    sis_palette_push(0x11);
    sis_palette_push(0x22);
    sis_palette_push(0x33);
    sis_palette_push(0x44);
    sis_palette_push(0x55);
    assert(at_b(FLOOR) == 0x11u);
    assert(at_b(FLOOR + 1u) == 0x22u);
    assert(at_b(FLOOR + 2u) == 0x33u);
    assert(at_b(CAP) == 0x55u);
    assert(at_u32(SIS_DISPQ_ADDR) == CAP);

    /* ---- E: $26D4E, AND THE TWO THINGS THE BOARD ROW CANNOT REACH ---
     *
     * tests/phosphor/diff_26d4e.rhai covers the guard, both wrap
     * boundaries and the pushed set over 33 vectors, against the real
     * ROM. These two are not a second copy of that.
     *
     * THE SIGNED MAXIMUM, which pins the WIDTH of the counter. The
     * ROM's `addq.b` at 127 wraps to -128, and the next call's sign
     * guard then finds the cycle switched off. A counter declared any
     * wider steps to 128 instead, finds it greater than 6, and carries
     * and pushes where the ROM goes quiet, so this vector fails for a
     * cell retyped off int8_t in the map and for a port that compares
     * the stepped value before narrowing it. The edit it does NOT
     * catch is writing the `++` as a cast or the other way round:
     * int8_t promotes, so the two are the same code.
     *
     * THE WHOLE PERIOD. Six vectors can show that the prescaler wraps
     * at 6 and the phase at 5; only a walk shows the two composing
     * into one push every seven calls and a cycle of six sets. */
    {
        sis_palcyc_pre = 127;
        sis_palcyc_phase = 2;
        memset(&image[SIS_DISPQ_ADDR], 0, 24);
        at_put32(SIS_DISPQ_ADDR, FLOOR);
        sis_palette_cycle();
        assert(sis_palcyc_pre == -128);
        assert(sis_palcyc_phase == 2);
        assert(at_b(FLOOR) == 0u);

        /* And from there the cycle is off until something reseeds it. */
        sis_palette_cycle();
        assert(sis_palcyc_pre == -128);
        assert(at_b(FLOOR) == 0u);
    }

    {
        static const uint8_t want[6] = {13, 14, 15, 16, 17, 12};
        int step;

        sis_palcyc_pre = 0;
        sis_palcyc_phase = 0;
        for (step = 0; step < 6; step++) {
            int call;

            memset(&image[SIS_DISPQ_ADDR], 0, 24);
            at_put32(SIS_DISPQ_ADDR, FLOOR);
            /* Six calls that do nothing, then the seventh. */
            for (call = 0; call < 6; call++) {
                sis_palette_cycle();
                assert(at_b(FLOOR) == 0u);
            }
            sis_palette_cycle();
            assert(at_b(FLOOR) == want[step]);
        }
        /* FORTY-TWO CALLS RETURN IT WHERE IT STARTED, which is the
         * claim neither counter makes on its own. */
        assert(sis_palcyc_pre == 0);
        assert(sis_palcyc_phase == 0);
    }

    /* ---- F: $26B88, THE COUNT SIGN, WHICH NO LIVE RECORD REACHES ----
     *
     * tests/phosphor/diff_26b88.rhai drains the real records out of the
     * real ROM tables over 36 vectors, and it is the better check of
     * the walk. What it cannot reach is a count byte with bit 7 set:
     * $26BB8 sign-extends that byte and $26BE4 compares it with `bge`,
     * so a negative count copies NOTHING, and every record Atari
     * shipped has a small positive one. Reading the byte unsigned
     * instead was mutated into the port and the board row passed.
     *
     * THAT MUTATION IS NOW CAUGHT TWICE OVER, and the second catch came
     * free with the carried table. An unsigned $FF count runs 255
     * iterations, and sis_dsttab is a bounded 67-entry C array, so UBSan
     * reports the read past its end at the line that makes it, before
     * this block's own assertion is reached. While the destinations were
     * a bus address, that overrun read whatever ROM followed the table
     * and said nothing.
     *
     * NEITHER TABLE IS STAGED ANY MORE. The destination comes from the
     * carried sis_dsttab and the record address from the carried
     * sis_rectab, so this case READS entry 0 of each rather than
     * writing one, and the record goes at the address entry 0 already
     * names. What it asserts on is the real color RAM word.
     *
     * THE RECORD'S ADDRESS IS NOW AN ANSWER AND NOT A CHOICE, which is
     * what lets the last case below pop a set OTHER than zero. While
     * the fixture wrote entry 0 it could only ever stage one record,
     * so nothing here could tell the index from a constant. */
    {
        const uint32_t dst = sis_dsttab[0];
        const uint32_t rec = sis_rectab[0];

        memset(&image[SIS_DISPQ_ADDR], 0, 24);

        /* One record: a count of -1, list 0, and a word that must not
         * be copied. */
        at_putb(rec, 0xFFu);             /* count: -1 */
        at_putb(rec + 1u, 0x00);         /* list 0 */
        at_put16(rec + 2u, 0xBEEFu);     /* the word it would copy */
        at_put16(dst, 0x0000u);

        /* TWO ENTRIES, AND NOT ONE, so the second assertion can fail.
         * With a single entry the pop is already done and written back
         * before the count is read, so a port that ABANDONED the drain
         * on a negative count would leave the identical cursor and the
         * check would be vacuous: that was the first version of this
         * block, and the mutation walked through it. Two entries
         * separate the two behaviors, because abandoning leaves the
         * lower one unpopped. */
        at_putb(SIS_DISPQ_ADDR + 4u, 0x00);          /* set 0 */
        at_putb(SIS_DISPQ_ADDR + 5u, 0x00);          /* set 0 again */
        at_put32(SIS_DISPQ_ADDR, SIS_DISPQ_ADDR + 6u);
        sis_palette_drain();

        /* NOTHING COPIED, and the queue drained ALL THE WAY: the
         * negative count skips the inner loop, it does not abandon the
         * pop or the records under it. */
        assert(at_u16(dst) == 0x0000u);
        assert(at_u32(SIS_DISPQ_ADDR) == SIS_DISPQ_ADDR + 4u);

        /* And the same record with a count of 1 DOES copy, which is
         * what says the staging above was reached at all. */
        at_putb(rec, 0x01);
        at_putb(SIS_DISPQ_ADDR + 4u, 0x00);
        at_put32(SIS_DISPQ_ADDR, SIS_DISPQ_ADDR + 5u);
        sis_palette_drain();
        assert(at_u16(dst) == 0xBEEFu);

        /* AND A SET THAT IS NOT ZERO, which is what says the popped
         * byte picks the entry at all. Every case above pops set 0, so
         * a port that ignored the byte and always took sis_rectab[0]
         * agreed with all of them; this one stages its record at entry
         * 1 and writes through a different destination, so taking the
         * wrong entry reads a count of zero and copies nothing.
         *
         * ENTRY 1 IS A DIFFERENT RECORD. Several entries in the table
         * repeat - four of them name the first record - so this would
         * prove nothing at an index that happened to be one of those. */
        {
            const uint32_t rec1 = sis_rectab[1];
            const uint32_t dst1 = sis_dsttab[1];

            assert(rec1 != rec);
            at_putb(rec1, 0x01);             /* count: 1 */
            at_putb(rec1 + 1u, 0x01);        /* list 1 */
            at_put16(rec1 + 2u, 0xCAFEu);
            at_put16(dst1, 0x0000u);

            at_putb(SIS_DISPQ_ADDR + 4u, 0x01);   /* set 1 */
            at_put32(SIS_DISPQ_ADDR, SIS_DISPQ_ADDR + 5u);
            sis_palette_drain();
            assert(at_u16(dst1) == 0xCAFEu);
        }
    }

    printf("test_palette: ok\n");
    return 0;
}
