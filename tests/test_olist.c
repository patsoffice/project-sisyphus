/* Host parity tests for src/olist.c. Extent contents ride on the
 * already-tested extents writer; these tests pin the list rules:
 * reset shape, clear range, spawn order and slot claim, the
 * full-list tail drop, and the bubble-pass swap rule. */
#include <stdint.h>
#include <stdio.h>

#include "olist.h"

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

/* Type-2 fixture record: mins 10, 10, 10 with size 6. */
static const uint8_t far_rec[24] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x00, 0x0D, 0x00, 0x00, 0x00, 0x0D, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00
};

/* Type-1 fixture record: contents only need to be readable. */
static const uint8_t near_rec[24] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x00, 0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00
};

int main(void)
{
    static struct sis_extent_head slots[SIS_OLIST_NSLOTS];
    static uint8_t list[SIS_OLIST_LISTLEN];
    static uint16_t mo[SIS_OLIST_MO_WORDS];
    static const uint8_t *const eff6[8] = {
        near_rec, NULL, NULL, NULL, NULL, NULL, NULL, NULL
    };
    static const uint8_t *const effe[8] = {
        NULL, NULL, NULL, NULL, NULL, far_rec, NULL, NULL
    };
    static const struct sis_ext_tables tables = {
        eff6, effe, NULL, NULL, NULL, NULL, NULL, NULL, NULL
    };
    unsigned int i;
    int s0;
    int s1;

    for (i = 0; i < SIS_OLIST_NSLOTS; ++i) {
        slots[i].type = 9;
        slots[i].index = 7;
        slots[i].v[0] = 1;
    }
    for (i = 0; i < SIS_OLIST_LISTLEN; ++i) {
        list[i] = 0x11;
    }
    sis_list_reset(slots, list);
    check(slots[0].type == 0, "reset type");
    check(slots[0].v[0] == 0x7FFF && slots[0].v[5] == 0x7FFF,
          "reset infinite bounds");
    check(slots[30].type == 0 && list[30] == 0xFF && list[31] == 0xFF,
          "reset tail fill");

    for (i = 0; i < SIS_OLIST_MO_WORDS; ++i) {
        mo[i] = 0xFFFF;
    }
    sis_mo_clear(mo, 1);
    check(mo[0] == 0xFFFF && mo[63] == 0xFFFF, "clear keeps head");
    check(mo[64] == 0 && mo[SIS_OLIST_MO_WORDS - 1] == 0,
          "clear covers param<<6 to end");

    /* Fresh slots still carry reset extents, so every scan stops
     * at the head and each spawn lands on the next free slot. */
    s0 = sis_spawn(slots, list, 1, 0, &tables);
    check(s0 == 0 && list[0] == 0 && list[1] == 0xFF, "first spawn");
    s1 = sis_spawn(slots, list, 2, 5, &tables);
    check(s1 == 1 && list[0] == 1 && list[1] == 0 && list[2] == 0xFF,
          "second spawn splices at head");

    /* Pin the scan-past path with explicit extents: slot 1 holds
     * a box at the origin, the fresh record sits far away. */
    slots[1].v[0] = 0;
    slots[1].v[1] = 0;
    slots[1].v[2] = 0;
    slots[1].v[3] = 4;
    slots[1].v[4] = 4;
    slots[1].v[5] = 4;
    s0 = sis_spawn(slots, list, 2, 5, &tables);
    check(s0 == 2 && list[0] == 1 && list[1] == 2 && list[2] == 0,
          "spawn scans past separated box");

    /* Bubble pass, in the ROM's direction: it swaps when $1A80A
     * answers non-zero and holds when it answers zero, which
     * tests/phosphor/diff_1a7a8.rhai pins on the board. Zero
     * means the first record sits strictly before the second,
     * so an already-ordered pair holds and a reversed one
     * swaps. */
    slots[0].v[0] = 0;
    slots[0].v[1] = 0;
    slots[0].v[2] = 0;
    slots[0].v[3] = 4;
    slots[0].v[4] = 4;
    slots[0].v[5] = 4;
    slots[1].v[0] = 10;
    slots[1].v[1] = 10;
    slots[1].v[2] = 10;
    slots[1].v[3] = 14;
    slots[1].v[4] = 14;
    slots[1].v[5] = 14;
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_pass(list, 1, slots);
    check(list[0] == 0 && list[1] == 1, "sort pass holds ordered");
    sis_sort_pass(list, 1, slots);
    check(list[0] == 0 && list[1] == 1, "sort pass holds again");

    /* The reverse: slot 1 now sits strictly before slot 0, so
     * the [0, 1] list swaps once and the result then holds. */
    slots[0].v[0] = 10;
    slots[0].v[1] = 10;
    slots[0].v[2] = 10;
    slots[0].v[3] = 14;
    slots[0].v[4] = 14;
    slots[0].v[5] = 14;
    slots[1].v[0] = 0;
    slots[1].v[1] = 0;
    slots[1].v[2] = 0;
    slots[1].v[3] = 4;
    slots[1].v[4] = 4;
    slots[1].v[5] = 4;
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_pass(list, 1, slots);
    check(list[0] == 1 && list[1] == 0, "sort pass swaps reversed");
    /* Once swapped the pair is in order, so the pass is stable
     * and leaves it alone rather than swapping back. */
    sis_sort_pass(list, 1, slots);
    check(list[0] == 1 && list[1] == 0, "sort pass settles");

    /* The boundary: a max sum equal to the next min sum still
     * counts as strictly before, so the pair holds. */
    slots[0].v[3] = 10;
    slots[0].v[4] = 10;
    slots[0].v[5] = 10;
    slots[0].v[0] = 0;
    slots[0].v[1] = 0;
    slots[0].v[2] = 0;
    slots[1].v[0] = 10;
    slots[1].v[1] = 10;
    slots[1].v[2] = 10;
    slots[1].v[3] = 20;
    slots[1].v[4] = 20;
    slots[1].v[5] = 20;
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_pass(list, 1, slots);
    check(list[0] == 0 && list[1] == 1, "sort pass holds touching");

    /* The three-pass sequence $26F3E runs, at k of 1, 2 and 3,
     * over five slots staged so slot i sits strictly before slot
     * i + 1. The orders below are what the board produced for
     * the same staging, recorded in
     * tests/phosphor/diff_1a7a8.rhai.
     *
     * The run does not finish the order: three bubble passes at
     * those strides are a partial sort network, so a second
     * sequence is what completes it. Asserting each step keeps
     * this honest about that. */
    {
        unsigned int s;

        for (s = 0; s < 5; ++s) {
            slots[s].v[0] = (int16_t)(s * 10);
            slots[s].v[1] = (int16_t)(s * 10);
            slots[s].v[2] = (int16_t)(s * 10);
            slots[s].v[3] = (int16_t)(s * 10 + 1);
            slots[s].v[4] = (int16_t)(s * 10 + 1);
            slots[s].v[5] = (int16_t)(s * 10 + 1);
        }
        list[0] = 1;
        list[1] = 2;
        list[2] = 3;
        list[3] = 0;
        list[4] = 4;
        list[5] = 0xFF;

        sis_sort_pass(list, 1, slots);
        check(list[0] == 1 && list[1] == 2 && list[2] == 0 &&
              list[3] == 3 && list[4] == 4, "three-pass k1");
        sis_sort_pass(list, 2, slots);
        check(list[0] == 0 && list[1] == 2 && list[2] == 1 &&
              list[3] == 3 && list[4] == 4, "three-pass k2");
        sis_sort_pass(list, 3, slots);
        check(list[0] == 0 && list[1] == 2 && list[2] == 1 &&
              list[3] == 3 && list[4] == 4, "three-pass k3");

        sis_sort_pass(list, 1, slots);
        sis_sort_pass(list, 2, slots);
        sis_sort_pass(list, 3, slots);
        check(list[0] == 0 && list[1] == 1 && list[2] == 2 &&
              list[3] == 3 && list[4] == 4, "three-pass second run");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all olist tests pass\n");
    return 0;
}
