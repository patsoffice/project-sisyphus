/* Object-list routines: reset, motion-object clear, sorted spawn,
 * and the single bubble pass. Bounds mirror the ROM exactly: the
 * scan stops at list entry 31, the shift never writes past entry
 * 30, and at most 31 slots exist, so a full list drops the oldest
 * tail byte the same way the original does.
 */
#include "olist.h"

#include "membus.h"
#include "memmap.h"

/* A record's six extent words, loaded the way the image holds them.
 * They are BIG-ENDIAN BYTES - native on a 68010 and byte-swapped on a
 * host - so sis_overlap is handed a converted copy rather than a cast
 * over the record. The cast was exact on a board and wrong anywhere
 * else, which is the same split sis_extents settled at its stores. */
static void load_v(const uint8_t *at, int16_t out[6])
{
    int i;

    for (i = 0; i < 6; i++)
        out[i] = (int16_t)rd_be16(at + (ptrdiff_t)i * 2);
}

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

    {
        int16_t fv[6];
        int16_t sv[6];

        load_v((const uint8_t *)fresh.v, fv);
        while (at < SIS_OLIST_NSLOTS && list[at] != SIS_OLIST_END) {
            load_v((const uint8_t *)slots[list[at]].v, sv);
            if (sis_overlap(sv, fv) != 0) {
                break;
            }
            ++at;
        }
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
/* ONE ARGUMENT, WHICH IS THE ROM'S OWN. $26F3E calls $1A7A8 three
 * times with nothing but the pass index; the queue and the compare
 * table are absolutes in its instructions, and both were parameters
 * here only because the port predates the map.
 *
 * BOTH WERE ALREADY SINGLE-VALUED, and both were spelled as LITERALS:
 * board.c:1342 wires `.list = (uint8_t *)0x4003BCu` and
 * board_rsp.c:656 `.idmap = 0x01F0E2u`, which are SIS_DLIST_ADDR and
 * SIS_IDMAP_ADDR. board_rsp.c's own note settles the first from the
 * ROM - "$26F58 loads #$4003BC and walks it to the $4003DB bound, and
 * sis_sort_by permutes the same bytes, so olist's `queue` and
 * sis_build's `list` name one 32-byte table with two readers."
 *
 * THE CONTEXT FIELDS STAY, as $18FD0's did: display.c reads both for
 * its own emitter at lines 195 and 254, so only the three sort calls
 * stopped being handed them and no wiring came out. */
void sis_sort_by(int32_t pass)
{
    uint8_t *list = SIS_AT(SIS_DLIST_ADDR);
    const uint32_t tab = SIS_IDMAP_ADDR;
    unsigned int k = (unsigned int)pass;
    unsigned int p = 0;
    unsigned int q = k;

    for (;;) {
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
        /* NO CAST NEEDED ANY MORE, which took a -Wcast-align pragma
         * with it: the words are loaded big-endian rather than
         * reinterpreted where they lie. */
        if (sis_boxover(
                SIS_AT(rd_be32(SIS_AT(tab + (uint32_t)list[p] * 4u))),
                SIS_AT(rd_be32(SIS_AT(tab + (uint32_t)list[q] * 4u))))
            != 0) {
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
