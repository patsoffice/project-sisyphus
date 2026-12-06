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

    /* Bubble pass: slot 0 sits strictly before slot 1, so a
     * [0, 1] list swaps and the resulting [1, 0] list holds. */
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
    check(list[0] == 1 && list[1] == 0, "sort pass swaps");
    sis_sort_pass(list, 1, slots);
    check(list[0] == 1 && list[1] == 0, "sort pass holds");

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all olist tests pass\n");
    return 0;
}
