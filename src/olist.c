/* Object-list routines: reset, motion-object clear, sorted spawn,
 * and the single bubble pass. Bounds mirror the ROM exactly: the
 * scan stops at list entry 31, the shift never writes past entry
 * 30, and at most 31 slots exist, so a full list drops the oldest
 * tail byte the same way the original does.
 */
#include "olist.h"

#include "membus.h"

void sis_list_reset(struct sis_extent_head *slots, uint8_t *list)
{
    unsigned int i;

    for (i = 0; i < SIS_OLIST_NSLOTS; ++i) {
        slots[i].type = 0;
        sis_extents(&slots[i], NULL);
        list[i] = SIS_OLIST_END;
    }
    list[SIS_OLIST_NSLOTS] = SIS_OLIST_END;
}

void sis_mo_clear(uint16_t *mo, unsigned param)
{
    unsigned int w = param << 6;

    for (; w != SIS_OLIST_MO_WORDS; ++w) {
        mo[w] = 0;
    }
}

/* Insert (type, index) in painter's order. Returns the slot used,
 * or -1 when no free slot exists or the list is full. */
int sis_spawn(struct sis_extent_head *slots, uint8_t *list,
              uint8_t type, uint8_t index,
              const struct sis_ext_tables *t)
{
    struct sis_extent_head fresh;
    unsigned int at = 0;
    unsigned int slot = 0;
    unsigned int q;

    fresh.type = type;
    fresh.index = index;
    sis_extents(&fresh, t);

    while (at < SIS_OLIST_NSLOTS && list[at] != SIS_OLIST_END &&
           sis_overlap(slots[list[at]].v, fresh.v) == 0) {
        ++at;
    }
    if (at >= SIS_OLIST_NSLOTS) {
        return -1;
    }
    while (slot < SIS_OLIST_NSLOTS && slots[slot].type != 0) {
        ++slot;
    }
    if (slot >= SIS_OLIST_NSLOTS) {
        return -1;
    }
    slots[slot].type = type;
    slots[slot].index = index;
    /* Entry 31 is never written: the shift caps at entry 30, so a
     * middle insert into a full list drops the old entry 30. */
    for (q = SIS_OLIST_NSLOTS; q > at; --q) {
        list[q] = list[q - 1];
    }
    list[at] = (uint8_t)slot;
    return (int)slot;
}

/* One bubble pass (FUN_0001A7A8): walk p from the head and q
 * from head + k, resolving each byte to its record through tab
 * and swapping byte pairs the overlap test rejects, stopping at
 * the terminator on either pointer or at the list end. $26F3E
 * runs this three times, at k of 1, 2 and 3.
 *
 * The swap direction is pinned on the board by
 * tests/phosphor/diff_1a7a8.rhai: the ROM swaps when $1A80A
 * answers non-zero and holds when it answers zero, which is the
 * pair already sitting in order. */
void sis_sort_by(uint8_t *list, unsigned k, const uint8_t *mem,
                 uint32_t tab)
{
    unsigned int p = 0;
    unsigned int q = k;

    for (;;) {
        const int16_t *a;
        const int16_t *b;

        if (p >= SIS_OLIST_LISTLEN || q >= SIS_OLIST_LISTLEN ||
            list[p] == SIS_OLIST_END || list[q] == SIS_OLIST_END) {
            return;
        }
        /* $1A7D2 and $1A7DE clear D0 before the move.b, so the
         * byte is zero-extended: every non-terminator byte is a
         * valid table index and the pass keeps comparing past
         * the table's own entries. This is NOT the build loop's
         * sign extension ($26F80 runs ext.w and ext.l), so the
         * two routines disagree on queue bytes past 0x7F and
         * the port reproduces both. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
        /* Records are even-aligned in work RAM, so record + 2
         * stays even and this cast keeps the alignment. */
        a = (const int16_t *)(mem +
                              rd_be32(mem + tab +
                                        (size_t)((uint32_t)list[p] *
                                                 4u)) + 2);
        b = (const int16_t *)(mem +
                              rd_be32(mem + tab +
                                        (size_t)((uint32_t)list[q] *
                                                 4u)) + 2);
#pragma GCC diagnostic pop
        /* $1A7E6: the ROM swaps when $1A80A answers non-zero and
         * holds when it answers zero, which is the pair already
         * being in order. */
        if (sis_overlap(a, b) != 0) {
            uint8_t t = list[p];

            list[p] = list[q];
            list[q] = t;
        }
        ++p;
        if (p == SIS_OLIST_LISTLEN) {
            break;
        }
        ++q;
        if (q == SIS_OLIST_LISTLEN) {
            return;
        }
    }
}
