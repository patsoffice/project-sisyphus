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
#include <string.h>

#include "membus.h"
#include "memmap.h"
#include "palette.h"

#define IMAGE_LEN 0x00401000u
#define FLOOR (SIS_DISPQ_ADDR + 4u)
#define CAP (SIS_DISPQ_ADDR + 7u)

static uint8_t image[IMAGE_LEN];

/* Stage a cursor and clear the queue, then push one value. */
static void push(uint32_t cursor, int16_t set)
{
    memset(&image[SIS_DISPQ_ADDR], 0, 24);
    at_put32(SIS_DISPQ_ADDR, cursor);
    sis_palette_push(set);
}

int main(void)
{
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

    printf("test_palette: ok\n");
    return 0;
}
