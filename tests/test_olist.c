/* Host parity tests for src/olist.c. Extent contents ride on the
 * already-tested extents writer; these tests pin the list rules:
 * reset shape, clear range, spawn order and slot claim, the
 * full-list tail drop, and the bubble-pass swap rule. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

/* Six extent shorts at rec + 2, the layout $1A80A reads. The
 * port keeps extents as native shorts (sis_extents writes
 * int16_t, sis_overlap reads int16_t), so the fixture stages
 * them with memcpy: staging big-endian bytes here would read
 * back byte-swapped on a little-endian host. */
static void putbox(uint8_t *mem, uint32_t rec, int16_t x0, int16_t y0,
                   int16_t z0, int16_t x1, int16_t y1, int16_t z1)
{
    int16_t v[6];

    v[0] = x0;
    v[1] = y0;
    v[2] = z0;
    v[3] = x1;
    v[4] = y1;
    v[5] = z1;
    memcpy(mem + rec + 2, v, sizeof v);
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
    /* Heap image: an out-of-range offset meets an ASan redzone
     * and aborts instead of landing in .bss padding. */
    uint8_t *mem = calloc(2048u, 1u);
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
     * swaps. Records ride in a flat image behind a fake id map,
     * the way $1F0E2 fronts the work-RAM records. */
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    for (i = 0; i < 2048u; ++i) {
        mem[i] = 0;
    }
    /* Table ids 0 to 4 point at five records; id 32 and id
     * 0x80 point past the table's own entries, the way real
     * queue bytes can. */
    for (i = 0; i < 5; ++i) {
        put32(mem, i * 4u, 0x300u + i * 0x20u);
    }
    put32(mem, 32u * 4u, 0x400u);
    put32(mem, 0x80u * 4u, 0x420u);

    /* Record 0 sits strictly before record 1, so the [0, 1]
     * pair holds, and holds again. */
    putbox(mem, 0x300u, 0, 0, 0, 4, 4, 4);
    putbox(mem, 0x320u, 10, 10, 10, 14, 14, 14);
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 0 && list[1] == 1, "sort holds ordered");
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 0 && list[1] == 1, "sort holds again");

    /* The reverse: record 1 now sits strictly before record 0,
     * so the [0, 1] list swaps once and the result then holds. */
    putbox(mem, 0x300u, 10, 10, 10, 14, 14, 14);
    putbox(mem, 0x320u, 0, 0, 0, 4, 4, 4);
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 1 && list[1] == 0, "sort swaps reversed");
    /* Once swapped the pair is in order, so the pass is stable
     * and leaves it alone rather than swapping back. */
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 1 && list[1] == 0, "sort settles");

    /* The boundary: a max sum equal to the next min sum still
     * counts as strictly before, so the pair holds. */
    putbox(mem, 0x300u, 0, 0, 0, 10, 10, 10);
    putbox(mem, 0x320u, 10, 10, 10, 20, 20, 20);
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 0 && list[1] == 1, "sort holds touching");

    /* The three-pass sequence $26F3E runs, at k of 1, 2 and 3,
     * over five records staged so record i sits strictly before
     * record i + 1. The orders below are what the board produced
     * for the same staging, recorded in
     * tests/phosphor/diff_1a7a8.rhai.
     *
     * The run does not finish the order: three bubble passes at
     * those strides are a partial sort network, so a second
     * sequence is what completes it. Asserting each step keeps
     * this honest about that. */
    {
        unsigned int s;

        for (s = 0; s < 5; ++s) {
            putbox(mem, 0x300u + s * 0x20u, (int16_t)(s * 10),
                   (int16_t)(s * 10), (int16_t)(s * 10),
                   (int16_t)(s * 10 + 1), (int16_t)(s * 10 + 1),
                   (int16_t)(s * 10 + 1));
        }
        list[0] = 1;
        list[1] = 2;
        list[2] = 3;
        list[3] = 0;
        list[4] = 4;
        list[5] = 0xFF;

        sis_sort_by(list, 1, mem, 0);
        check(list[0] == 1 && list[1] == 2 && list[2] == 0 &&
              list[3] == 3 && list[4] == 4, "three-pass k1");
        sis_sort_by(list, 2, mem, 0);
        check(list[0] == 0 && list[1] == 2 && list[2] == 1 &&
              list[3] == 3 && list[4] == 4, "three-pass k2");
        sis_sort_by(list, 3, mem, 0);
        check(list[0] == 0 && list[1] == 2 && list[2] == 1 &&
              list[3] == 3 && list[4] == 4, "three-pass k3");

        sis_sort_by(list, 1, mem, 0);
        sis_sort_by(list, 2, mem, 0);
        sis_sort_by(list, 3, mem, 0);
        check(list[0] == 0 && list[1] == 1 && list[2] == 2 &&
              list[3] == 3 && list[4] == 4, "three-pass second run");
    }

    /* An out-of-range byte does not end the pass. Record 0's
     * maxes bottom out at -0x8000, so its max sum sits at or
     * below every byte-32 record's min sum and the head holds
     * whatever the table's tail holds; the tail pair then swaps,
     * which is what pins that the pass kept comparing past the
     * out-of-range byte instead of bailing like the old >= nv
     * guard did. The board runs this same shape in
     * tests/phosphor/diff_1a7a8.rhai and lands on the same
     * order. */
    putbox(mem, 0x300u, 0, 0, 0, -32768, -32768, -32768);
    putbox(mem, 0x400u, 10, 10, 10, 14, 14, 14);
    putbox(mem, 0x320u, 0, 0, 0, 4, 4, 4);
    list[0] = 0;
    list[1] = 32;
    list[2] = 1;
    list[3] = 0xFF;
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 0 && list[1] == 1 && list[2] == 32 &&
          list[3] == 0xFF, "sort holds then swaps past range");

    /* The other direction: record 0 sits strictly after the
     * byte-32 record, so the head swaps, and record 0 sits
     * strictly before record 1, so the tail holds. Same pin:
     * the pass compared both pairs. */
    putbox(mem, 0x300u, 10, 10, 10, 14, 14, 14);
    putbox(mem, 0x400u, 0, 0, 0, 4, 4, 4);
    putbox(mem, 0x320u, 20, 20, 20, 24, 24, 24);
    list[0] = 0;
    list[1] = 32;
    list[2] = 1;
    list[3] = 0xFF;
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 32 && list[1] == 0 && list[2] == 1 &&
          list[3] == 0xFF, "sort swaps then holds past range");

    /* Byte 0x80 pins the zero extension: $1A7D2 clears D0 before
     * the move.b, so 0x80 reads tab + 0x200, while a
     * sign-extending port would wrap back before the table.
     * Record 0x80 sits strictly after record 0, so the head
     * swaps, and record 0 sits strictly before record 1, so the
     * tail holds. */
    putbox(mem, 0x420u, 20, 20, 20, 24, 24, 24);
    putbox(mem, 0x300u, 0, 0, 0, 4, 4, 4);
    putbox(mem, 0x320u, 30, 30, 30, 34, 34, 34);
    list[0] = 0x80;
    list[1] = 0;
    list[2] = 1;
    list[3] = 0xFF;
    sis_sort_by(list, 1, mem, 0);
    check(list[0] == 0 && list[1] == 0x80 && list[2] == 1 &&
          list[3] == 0xFF, "sort zero-extends past 0x7f");

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all olist tests pass\n");
    free(mem);
    return 0;
}
