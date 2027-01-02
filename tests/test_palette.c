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
#define CAP (&sis_dispq_buf[3])

static uint8_t *image;

/* Stage a cursor and clear the queue, then push one value. THE QUEUE IS
 * A C OBJECT: uint8_t *sis_dispq walking uint8_t sis_dispq_buf[4], so
 * the fixture assigns the pointer rather than poking the cell's address
 * in the image, which is not the storage the port reads. */
static void push(uint8_t *cursor, int16_t set)
{
    memset(sis_dispq_buf, 0, sizeof sis_dispq_buf);
    sis_dispq = cursor;
    sis_palette_push(set);
}

int main(void)
{
    image = calloc(1, IMAGE_LEN);
    assert(image != NULL);
    sis_host_image = image;

    /* A: A CURSOR INSIDE THE QUEUE WRITES THERE AND ADVANCES ONE. */
    push(sis_dispq_buf, 0x11);
    assert(sis_dispq_buf[0] == 0x11u);
    assert(sis_dispq == &sis_dispq_buf[1]);

    push(&sis_dispq_buf[1], 0x22);
    assert(sis_dispq_buf[1] == 0x22u);
    assert(sis_dispq == &sis_dispq_buf[2]);

    /* B: THE LAST CELL BEFORE THE CAP STILL ADVANCES TO IT. */
    push(&sis_dispq_buf[2], 0x33);
    assert(sis_dispq_buf[2] == 0x33u);
    assert(sis_dispq == CAP);

    /* C: AT THE CAP THE WRITE HAPPENS AND THE CURSOR HOLDS. This is the
     * push whose byte nothing ever reads: $26B88 pops the byte BELOW the
     * cursor, so a cursor parked at the cap never yields $40040F. */
    push(CAP, 0x44);
    assert(sis_dispq_buf[3] == 0x44u);
    assert(sis_dispq == CAP);

    /* A CURSOR OUTSIDE THE QUEUE IS THE BOARD ROW'S, NOT THIS TEST'S.
     * tests/phosphor/diff_26b66.rhai stages both against the real ROM:
     * Q3 "26b66-past" puts the cursor at $400410 and watches it pulled
     * back to $40040F, and Q4 "26b66-below" puts it at $400404 and
     * watches it advance to $400405 rather than being pushed up to the
     * queue. Here the cursor is a uint8_t * into a four-byte object, so
     * those two can only be written as a write past the end and a
     * compare against an unrelated object - undefined both, and the
     * first is what ASan exists to catch. They were a second copy of
     * Q3 and Q4 when this test poked the image instead. */

    /* F: THE ARGUMENT IS A WORD AND ONLY ITS LOW BYTE IS STORED. The ROM
     * reads `move.w (0x6,SP)` and then stores `move.b`, so $1234 leaves
     * $34 behind and nothing at all above it. */
    push(sis_dispq_buf, 0x1234);
    assert(sis_dispq_buf[0] == 0x34u);
    assert(sis_dispq_buf[1] == 0x00u);
    assert(sis_dispq == &sis_dispq_buf[1]);

    /* G: AND A HIGH BYTE GOES THROUGH WHOLE, which is what keeps F from
     * passing on a port that masked the value rather than truncating
     * it. */
    push(sis_dispq_buf, (int16_t)0x00FF);
    assert(sis_dispq_buf[0] == 0xFFu);
    assert(sis_dispq == &sis_dispq_buf[1]);

    /* H: THE QUEUE FILLS THREE DEEP AND THEN SATURATES, which is the
     * sequence the game actually produces: four pushes from an empty
     * queue leave the cursor at the cap with the fourth byte in the cell
     * the drain cannot reach.
     *
     * THE FIFTH PUSH OVERWRITES THE FOURTH, so the byte at the cap is
     * the LAST thing pushed and the three below it are the first three.
     * A port that grew the queue instead would leave $11 $22 $33 $44 and
     * a cursor past the cap. */
    memset(sis_dispq_buf, 0, sizeof sis_dispq_buf);
    sis_dispq = sis_dispq_buf;
    sis_palette_push(0x11);
    sis_palette_push(0x22);
    sis_palette_push(0x33);
    sis_palette_push(0x44);
    sis_palette_push(0x55);
    assert(sis_dispq_buf[0] == 0x11u);
    assert(sis_dispq_buf[1] == 0x22u);
    assert(sis_dispq_buf[2] == 0x33u);
    assert(sis_dispq_buf[3] == 0x55u);
    assert(sis_dispq == CAP);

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
        memset(sis_dispq_buf, 0, sizeof sis_dispq_buf);
        sis_dispq = sis_dispq_buf;
        sis_palette_cycle();
        assert(sis_palcyc_pre == -128);
        assert(sis_palcyc_phase == 2);
        assert(sis_dispq_buf[0] == 0u);

        /* And from there the cycle is off until something reseeds it. */
        sis_palette_cycle();
        assert(sis_palcyc_pre == -128);
        assert(sis_dispq_buf[0] == 0u);
    }

    {
        static const uint8_t want[6] = {13, 14, 15, 16, 17, 12};
        int step;

        sis_palcyc_pre = 0;
        sis_palcyc_phase = 0;
        for (step = 0; step < 6; step++) {
            int call;

            memset(sis_dispq_buf, 0, sizeof sis_dispq_buf);
            sis_dispq = sis_dispq_buf;
            /* Six calls that do nothing, then the seventh. */
            for (call = 0; call < 6; call++) {
                sis_palette_cycle();
                assert(sis_dispq_buf[0] == 0u);
            }
            sis_palette_cycle();
            assert(sis_dispq_buf[0] == want[step]);
        }
        /* FORTY-TWO CALLS RETURN IT WHERE IT STARTED, which is the
         * claim neither counter makes on its own. */
        assert(sis_palcyc_pre == 0);
        assert(sis_palcyc_phase == 0);
    }

    /* ---- F: $26B88, THE COUNT AS A BOUND AND THE POPPED BYTE ----
     *
     * tests/phosphor/diff_26b88.rhai drains the real records over 36
     * vectors and is the better check of the walk; it also proves the
     * carried words match Atari's, because perturbing one by a single
     * bit reddens it.
     *
     * WHAT THIS BLOCK USED TO DO AND CANNOT ANY MORE. It staged a
     * record into the image at the address sis_rectab[0] named, which
     * let it reach a count byte with bit 7 set: $26BB8 sign-extends
     * that byte and $26BE4 compares it with `bge`, so a negative count
     * copies NOTHING. Reading the byte unsigned was mutated into the
     * port and the board row passed, so this was the only thing that
     * caught it. The records are now carried C data, so no check can
     * fabricate one: every record Atari shipped has a small positive
     * count, and the signed read is kept for faithfulness while NOTHING
     * EXERCISES IT. That is stated rather than papered over.
     *
     * WHAT IS STILL REACHABLE is the count as a bound and the popped
     * byte as the index, and both are checked below against the real
     * tables. */
    {
        const struct sis_palpatch *const r0 = sis_rectab[0];
        const struct sis_palpatch *const r1 = sis_rectab[1];
        int16_t i;

        /* The field is signed, which is the one half of the arm above
         * that an edit can still break: declaring it unsigned makes
         * this fail. */
        {
            const struct sis_palpatch probe = { -1, -1, NULL };

            assert(probe.count < 0);
            assert(probe.slot < 0);
        }

        /* TWO DIFFERENT RECORDS OVER THE SAME DESTINATIONS. Sets 0 and
         * 1 both write four words from slot 0, so the destinations
         * cannot tell them apart and only the words can - which is what
         * makes the second drain below a real check of the popped byte
         * rather than of the slot. */
        assert(r0 != r1);
        assert(r0->slot == r1->slot);
        assert(r0->count == r1->count);
        assert(r0->word[0] != r1->word[0]);

        memset(sis_dispq_buf, 0, sizeof sis_dispq_buf);
        for (i = 0; i <= r0->count; i++) {
            at_put16(sis_dsttab[i], 0x0000u);
        }

        sis_dispq_buf[0] = 0x00;                     /* set 0 */
        sis_dispq_buf[1] = 0x00;                     /* set 0 again */
        sis_dispq = &sis_dispq_buf[2];
        sis_palette_drain();

        /* THE COUNT BOUNDS THE LOOP: every word of the record lands,
         * and the destination one past it does not. A port that wrote
         * a fixed number of words fails the second half. */
        for (i = 0; i < r0->count; i++) {
            assert(at_u16(sis_dsttab[i]) == r0->word[i]);
        }
        assert(at_u16(sis_dsttab[r0->count]) == 0x0000u);

        /* And the queue drained ALL THE WAY, not one entry of two. */
        assert(sis_dispq == sis_dispq_buf);

        /* A SET THAT IS NOT ZERO, which is what says the popped byte
         * picks the entry at all. A port that ignored the byte and
         * always took sis_rectab[0] agrees with every case above. */
        sis_dispq_buf[0] = 0x01;                     /* set 1 */
        sis_dispq = &sis_dispq_buf[1];
        sis_palette_drain();

        for (i = 0; i < r1->count; i++) {
            assert(at_u16(sis_dsttab[i]) == r1->word[i]);
        }
    }

    printf("test_palette: ok\n");
    return 0;
}
