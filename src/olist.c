/* Object-list routines: reset, motion-object clear, sorted spawn,
 * and the single bubble pass. Bounds mirror the ROM exactly: the
 * scan stops at list entry 31, the shift never writes past entry
 * 30, and at most 31 slots exist, so a full list drops the oldest
 * tail byte the same way the original does.
 */
#include "olist.h"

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

/* One bubble pass over extent blocks resolved by list value.
 * Values at or past nv stop the scan like a terminator; the ROM
 * reads its pointer table out of range there instead, so inputs
 * must keep values inside the table. */
void sis_sort_by(uint8_t *list, unsigned k, const int16_t **v,
                 unsigned nv)
{
    unsigned int p = 0;
    unsigned int q = k;

    for (;;) {
        if (p >= SIS_OLIST_LISTLEN || q >= SIS_OLIST_LISTLEN ||
            list[p] == SIS_OLIST_END || list[q] == SIS_OLIST_END ||
            list[p] >= nv || list[q] >= nv) {
            return;
        }
        /* $1A7E6: the ROM swaps when $1A80A answers non-zero and
         * holds when it answers zero, which is the pair already
         * being in order. */
        if (sis_overlap(v[list[p]], v[list[q]]) != 0) {
            uint8_t a = list[p];
            uint8_t b = list[q];
            list[p] = b;
            list[q] = a;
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

/* One bubble pass (FUN_0001A7A8): walk p from the head and q
 * from head + k, swapping byte pairs the overlap test rejects,
 * stopping at the terminator on either pointer or at the list
 * end. $26F3E runs this three times, at k of 1, 2 and 3.
 *
 * The swap direction is pinned on the board by
 * tests/phosphor/diff_1a7a8.rhai: the ROM swaps when $1A80A
 * answers non-zero and holds when it answers zero, which is the
 * pair already sitting in order. */
void sis_sort_pass(uint8_t *list, unsigned k,
                   const struct sis_extent_head *slots)
{
    const int16_t *v[SIS_OLIST_NSLOTS];
    unsigned int i;

    for (i = 0; i < SIS_OLIST_NSLOTS; ++i) {
        v[i] = slots[i].v;
    }
    sis_sort_by(list, k, v, SIS_OLIST_NSLOTS);
}
