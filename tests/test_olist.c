/* Host parity tests for src/olist.c. Extent contents ride on the
 * already-tested extents writer; these tests pin the list rules:
 * reset shape, clear range, spawn order and slot claim, the
 * full-list tail drop, and the bubble-pass swap rule. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "olist.h"

#include "membus.h"
#include "memmap.h"

static int failures = 0;

static void put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1] = (uint8_t)v;
}

/* A slot's extent word, read and written the way the image holds it:
 * big-endian, which is native on a 68010 and swapped here. */
static int16_t slot_v(const struct sis_extent_head *s, unsigned int i)
{
    const uint8_t *p = (const uint8_t *)s->v + (ptrdiff_t)i * 2;

    return (int16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static void set_slot_v(struct sis_extent_head *s, unsigned int i, int16_t v)
{
    uint8_t *p = (uint8_t *)s->v + (ptrdiff_t)i * 2;

    p[0] = (uint8_t)((uint16_t)v >> 8);
    p[1] = (uint8_t)v;
}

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

/* Six extent shorts at rec + 2, the layout $1A80A reads. STAGED
 * BIG-ENDIAN, as the image holds them: this used to memcpy native
 * shorts, because sis_extents wrote native shorts and sis_overlap was
 * handed a cast over them. Both ends read and write big-endian now,
 * so a board and a host agree - see extents.c's stores. */
static void putbox(uint8_t *mem, uint32_t rec, int16_t x0, int16_t y0,
                   int16_t z0, int16_t x1, int16_t y1, int16_t z1)
{
    put16(mem, rec + 2u, (uint16_t)x0);
    put16(mem, rec + 4u, (uint16_t)y0);
    put16(mem, rec + 6u, (uint16_t)z0);
    put16(mem, rec + 8u, (uint16_t)x1);
    put16(mem, rec + 10u, (uint16_t)y1);
    put16(mem, rec + 12u, (uint16_t)z1);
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
    /* Heap image: an out-of-range offset meets an ASan redzone
     * and aborts instead of landing in .bss padding.
     *
     * IT SPANS THE QUEUE NOW, because sis_sort_by reads the queue at
     * $4003BC and the compare table at $1F0E2 out of the map rather
     * than taking them. `list` is a pointer INTO the image at that
     * address instead of an array of its own, which carries all its
     * other uses here unchanged - nothing takes its sizeof. About 4.2
     * MB, demand-paged, so the untouched middle costs nothing. */
    uint8_t *mem = calloc(SIS_DLIST_ADDR + 0x40u, 1u);
    uint8_t *list;
    static uint16_t mo[SIS_OLIST_MO_WORDS];
    /* THE TABLES LIVE IN THE IMAGE NOW, because an entry is an
     * address that sis_extents reads through SIS_AT rather than a
     * pointer it dereferences. The records are copied in beside them
     * and the entries hold their offsets. */
#define O_NEAR 0x400u
#define O_FAR 0x440u
    /* SEVEN ENTRIES, NOT NINE: the first two were $1EFF6 and
     * $1EFFE under this fixture's own addresses, and both are
     * map tables sis_extents reads itself. */
    static const struct sis_ext_tables tables = {
        0, 0, 0, 0, 0, 0, 0
    };
    unsigned int i;
    int s0;
    int s1;

    if (mem == NULL) {
        printf("FAIL image allocation\n");
        return 1;
    }
    sis_host_image = mem;
    list = mem + SIS_DLIST_ADDR;
    memcpy(mem + O_NEAR, near_rec, sizeof near_rec);
    memcpy(mem + O_FAR, far_rec, sizeof far_rec);
    put32(mem, SIS_EXTAB_T1_ADDR, O_NEAR);
    put32(mem, SIS_EXTAB_T2_ADDR + 5u * 4u, O_FAR);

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
    /* Big-endian, as sis_extents writes them. */
    check(slot_v(&slots[0], 0) == 0x7FFF && slot_v(&slots[0], 5) == 0x7FFF,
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
    set_slot_v(&slots[1], 0, 0);
    set_slot_v(&slots[1], 1, 0);
    set_slot_v(&slots[1], 2, 0);
    set_slot_v(&slots[1], 3, 4);
    set_slot_v(&slots[1], 4, 4);
    set_slot_v(&slots[1], 5, 4);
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
    for (i = 0; i < 2048u; ++i) {
        mem[i] = 0;
    }
    /* Table ids 0 to 4 point at five records; id 32 and id
     * 0x80 point past the table's own entries, the way real
     * queue bytes can. AT $1F0E2, the compare table's own address,
     * since sis_sort_by reads it from the map; the records it points
     * AT stay low, because those are reached through the table. */
    for (i = 0; i < 5; ++i) {
        put32(mem, SIS_IDMAP_ADDR + i * 4u, 0x300u + i * 0x20u);
    }
    put32(mem, SIS_IDMAP_ADDR + 32u * 4u, 0x400u);
    put32(mem, SIS_IDMAP_ADDR + 0x80u * 4u, 0x420u);

    /* Record 0 sits strictly before record 1, so the [0, 1]
     * pair holds, and holds again. */
    putbox(mem, 0x300u, 0, 0, 0, 4, 4, 4);
    putbox(mem, 0x320u, 10, 10, 10, 14, 14, 14);
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_by(1);
    check(list[0] == 0 && list[1] == 1, "sort holds ordered");
    sis_sort_by(1);
    check(list[0] == 0 && list[1] == 1, "sort holds again");

    /* The reverse: record 1 now sits strictly before record 0,
     * so the [0, 1] list swaps once and the result then holds. */
    putbox(mem, 0x300u, 10, 10, 10, 14, 14, 14);
    putbox(mem, 0x320u, 0, 0, 0, 4, 4, 4);
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_by(1);
    check(list[0] == 1 && list[1] == 0, "sort swaps reversed");
    /* Once swapped the pair is in order, so the pass is stable
     * and leaves it alone rather than swapping back. */
    sis_sort_by(1);
    check(list[0] == 1 && list[1] == 0, "sort settles");

    /* The boundary: a max sum equal to the next min sum still
     * counts as strictly before, so the pair holds. */
    putbox(mem, 0x300u, 0, 0, 0, 10, 10, 10);
    putbox(mem, 0x320u, 10, 10, 10, 20, 20, 20);
    list[0] = 0;
    list[1] = 1;
    list[2] = 0xFF;
    sis_sort_by(1);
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

        sis_sort_by(1);
        check(list[0] == 1 && list[1] == 2 && list[2] == 0 &&
              list[3] == 3 && list[4] == 4, "three-pass k1");
        sis_sort_by(2);
        check(list[0] == 0 && list[1] == 2 && list[2] == 1 &&
              list[3] == 3 && list[4] == 4, "three-pass k2");
        sis_sort_by(3);
        check(list[0] == 0 && list[1] == 2 && list[2] == 1 &&
              list[3] == 3 && list[4] == 4, "three-pass k3");

        sis_sort_by(1);
        sis_sort_by(2);
        sis_sort_by(3);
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
    sis_sort_by(1);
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
    sis_sort_by(1);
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
    sis_sort_by(1);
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
