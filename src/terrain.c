/* The terrain chain behind $16EC6. */
#include "terrain.h"

#include "memmap.h"

#include "level.h"
#include "machine.h"
#include "membus.h"

/* ROR.L by a count the ROM always keeps under 32.
 *
 * KEEP THIS, and do not "simplify" $1A9CC's use of it. Tracking the
 * two halves as separate uint16_t instead looks cleaner and measured
 * SLOWER - 2967 cycles against 2585 - because reaching the high half
 * that way needs a shift of 12 and THE 68010 CANNOT ENCODE A SHIFT
 * IMMEDIATE ABOVE 8. GCC emits `moveq #12,%d0; lslw %d0,%d1`, a
 * variable shift costing 8 + 2*12 cycles, where `ror.l #4` reaches the
 * same bits for 8 + 2*4. The ROM's rotate-and-swap idiom is not a
 * quirk; it is the cheap encoding. */
static uint32_t ror32(uint32_t v, unsigned int n)
{
    return (v >> n) | (v << (32u - n));
}

/* SWAP: exchange the halves. */
static uint32_t swap32(uint32_t v)
{
    return (v >> 16) | (v << 16);
}

/* OR.W into the low word, high half untouched. */
static uint32_t orw(uint32_t d, uint16_t s)
{
    return (d & 0xFFFF0000u) | (uint16_t)((uint16_t)d | s);
}

void sis_stage_access(struct sis_accessreq *stage, uint32_t entry,
                    uint16_t arg)
{
    stage->entry = entry;
    stage->arg = arg;
    stage->n++;
    /* Recorded first, so a perform that faults still leaves the
     * request behind for whatever reads the witness afterwards. */
    if (stage->perform != NULL)
        stage->perform(entry, arg);
}

/* -O2 FOR THIS ONE FUNCTION. The tree is built at -Os because -O2
 * across the whole port expanded it about 2.6x and filled 122K of 128K
 * with 40% of the routines ported - that decision stands. But the
 * expansion is not uniform, and measuring found it pays here and
 * nowhere cheap: at -O2 this routine goes 1.45x to 1.25x against the
 * ROM, where $1ABD4, $26B66 and $121A6 do not move at all, being
 * dominated by call overhead no optimisation level touches.
 *
 * So the flag is spent where it earns rather than everywhere. */
__attribute__((optimize("O2")))
void sis_1a9cc(uint32_t dst, uint32_t src)
{
    uint8_t *d = SIS_AT(dst);
    const uint8_t *s = SIS_AT(src);
    /* The end, not a pass counter. With both, GCC merged them into one
     * induction variable - the offset - and then had to reload the base
     * from the stack every iteration and write INDEXED, which cost more
     * than the counter saved. 54 bytes: five rounds of ten and one of
     * four, the sixth stopping after its first long. */
    const uint8_t *last = d + 54;

    for (;;) {
        uint32_t d0;
        uint32_t d1;

        /* $1A9D8 to $1A9F4: the first long. */
        d1 = (uint16_t)(rd_be16(s) << 6);
        d0 = ror32(rd_be16(s + 8u), 4);
        d0 = orw(d0, (uint16_t)d1);
        d0 = swap32(d0);
        d1 = (uint16_t)(rd_be16(s + 0x10u) << 2);
        d0 = orw(d0, (uint16_t)d1);
        /* $1A9F0 is an or.b, so only the low byte. */
        d0 = (d0 & 0xFFFFFF00u) |
            (uint8_t)((uint8_t)d0 | s[0x18u]);
        wr_be32(d, d0);
        d += 4;

        /* $1A9F6: tested here, after that long, so the sixth pass
         * stops with only four bytes written. */
        if (d == last)
            return;

        /* $1A9FE to $1AA22: the second long. */
        d1 = (uint16_t)(rd_be16(s + 0x18u) << 8);
        d0 = ror32(rd_be16(s + 0x20u), 2);
        d0 = orw(d0, (uint16_t)d1);
        d0 = swap32(d0);
        d1 = (uint16_t)(rd_be16(s + 0x28u) << 4);
        d0 = orw(d0, (uint16_t)d1);
        /* $1AA1E rotates all 32 bits of a freshly zero-extended
         * word, and both halves of the result are used: the low
         * one here and the high one after the swap below. */
        d1 = ror32(rd_be16(s + 0x30u), 6);
        d0 = orw(d0, (uint16_t)d1);
        wr_be32(d, d0);
        d += 4;

        /* $1AA24 to $1AA2A: the trailing word carries what the
         * rotate pushed into the high half. */
        d1 = swap32(d1);
        d1 = orw(d1, rd_be16(s + 0x38u));
        wr_be16(d, (uint16_t)d1);
        d += 2;

        s += 0x40u;
    }
}

int32_t sis_1abd4(int32_t key)
{
    /* POINTERS, NOT OFFSETS, and the reason is the 68010's addressing
     * modes. With the cursor as an offset this read compiled to
     * `move.w (0,A1,D0.L),D4` - indexed, with the effective address
     * recomputed every iteration - where the ROM holds the cursor in
     * an address register and reads `cmp.w (A2),D1`. Ten iterations of
     * that EA arithmetic was most of a 2.55x cycle ratio against the
     * ROM. A pointer gives the compiler the address register.
     *
     * The cursor leaves [lo,hi] between the move and the clamp, by
     * design - the ROM overshoots and corrects. It stays inside the
     * image either way: the step starts at 1024 and the table it walks
     * is nowhere near an end of the address space. */
    const uint8_t *lo = SIS_AT(rd_be32(sis_tsearch_bounds));
    const uint8_t *hi = SIS_AT(rd_be32(sis_tsearch_bounds + 4));
    const uint8_t *cur = lo;
    uint32_t step = 1024u;
    uint16_t k = (uint16_t)key;

    for (;;) {
        uint16_t v = rd_be16(cur);

        /* $1ABEE is cmp.w then bcc, so the ordering is UNSIGNED -
         * which pointer comparison also is. */
        if (k < v)
            cur -= step;
        else if (k == v)
            return (int32_t)((uint32_t)(cur - lo) >> 1);
        else
            cur += step;

        /* $1AC06: the high bound is tested first, and when it
         * fires the low one is skipped. */
        if (cur > hi)
            cur = hi;
        else if (cur < lo)
            cur = lo;

        /* $1AC14. Reaching zero is what makes an absent key spin
         * for ever - see the header. */
        step >>= 1;
    }
}

/* The general path: rebase the non-zero corners, pack them, and
 * walk the key table for the result. $1AB7C. */
static int16_t tclass_general(const struct sis_tclass *t,
                              int16_t ref, int16_t v0, int16_t v1,
                              int16_t v2, int16_t v3)
{
    int16_t adj = (int16_t)(128 - ref);
    uint32_t key;
    const uint8_t *base;
    const uint8_t *at;

    if (v1 != 0)
        v1 = (int16_t)(v1 + adj);
    if (v2 != 0)
        v2 = (int16_t)(v2 + adj);
    if (v3 != 0)
        v3 = (int16_t)(v3 + adj);
    if (v0 != 0)
        v0 = (int16_t)(v0 + adj);

    /* $1AB9A: corner1:corner2 swapped into the high word, then
     * corner3:corner0 written over the low one. */
    key = (uint32_t)(uint16_t)(((uint16_t)v1 << 8) + (uint16_t)v2) << 16;
    key |= (uint32_t)(uint16_t)(((uint16_t)v3 << 8) + (uint16_t)v0);

    /* $1AA44 and $1AA4A: two loads to the base. */
    base = SIS_AT(at_u32(at_u32(t->keyptr)));
    at = base;
    for (;;) {
        uint32_t here = rd_be32(at);

        at += 4;
        if (here == 0xFFFFFFFFu)
            break;
        if (rd_be32(at) == key)
            break;
    }
    /* The ROM's answer is the DISPLACEMENT, so the pointer walk has
     * to be differenced rather than returned. */
    return (int16_t)(uint16_t)(uint32_t)(at - base);
}

/* NO `mem`, and it bought nothing measurable: 1.01x..1.07x against the
 * ROM per call before and the same after, 9873 cycles to 9815 on the
 * cheapest call. The twenty-two passes are dominated by sis_1abd4 and
 * by tclass_general's table walk, both of which were already reaching
 * memory absolutely. The base went for the same reason $18FD0's did -
 * a ROM3 routine that takes one cannot be called from a board without
 * a shim - and not for the cycles. */
void sis_1aa38(const struct sis_tclass *t, int32_t flag,
               int32_t ref, uint32_t groups)
{
    int16_t r = (int16_t)ref;
    /* A CURSOR, not an offset: the four reads and the store below are
     * displacements off one register in the ROM, and every pass of
     * this loop pays for them. */
    uint8_t *at = SIS_AT(groups);
    int16_t left = 22;

    for (;;) {
        int16_t v0;
        int16_t v1;
        int16_t v2;
        int16_t v3;
        int16_t lo;
        int16_t hi;
        int16_t code;

        /* $1AA50 */
        left = (int16_t)(left - 1);
        if (left < 0)
            return;
        if (left == 0 && (int16_t)flag != 0) {
            /* $1AA5E: the last group is zeroed, not classified. */
            wr_be16(at, 0);
            return;
        }

        v0 = (int16_t)rd_be16(at);
        v1 = (int16_t)rd_be16(at + 2);
        v2 = (int16_t)rd_be16(at + 4);
        v3 = (int16_t)rd_be16(at + 6);
        at += 8;
        lo = (int16_t)(r - 64);
        hi = (int16_t)(r + 64);

        if (v0 != 0 && v0 < 4096) {
            /* $1AA7C: the quick exit, before anything else is
             * looked at. */
            code = v0;
        } else if ((v0 != 0 && (lo > v0 || hi <= v0)) ||
                   (v1 != 0 && (lo > v1 || hi <= v1)) ||
                   (v2 != 0 && (lo > v2 || hi <= v2)) ||
                   (v3 != 0 && (lo > v3 || hi <= v3))) {
            code = tclass_general(t, r, v0, v1, v2, v3);
        } else if (v0 == v1 && v1 == v2 && v2 == v3) {
            /* $1AAD0: four the same. */
            code = (int16_t)(v0 == 0 ? 0 : v0 - r - 4032);
        } else {
            int16_t a = v0;
            int16_t b;

            /* $1AAE0: the second distinct value. */
            if (a != v1)
                b = v1;
            else if (a != v2)
                b = v2;
            else
                b = v3;

            /* $1AAF8: corners 2 and 3 must be one of the two. */
            if ((a != v2 && b != v2) || (a != v3 && b != v3)) {
                code = tclass_general(t, r, v0, v1, v2, v3);
            } else {
                /* $1AB0A: the larger, and the gap - which a zero
                 * smaller value turns into 4096. */
                int16_t big;
                int16_t diff;
                int16_t band;

                if (a > b) {
                    big = a;
                    diff = (int16_t)(b == 0 ? 4096 : a - b);
                } else {
                    big = b;
                    diff = (int16_t)(a == 0 ? 4096 : b - a);
                }

                if (diff == 4096) {
                    band = 31;
                } else if (diff > 96) {
                    band = -1;
                } else {
                    band = (int16_t)rd_be16(t->difftab +
                                            (size_t)(uint16_t)diff * 2u);
                }

                if (band < 0) {
                    code = tclass_general(t, r, v0, v1, v2, v3);
                } else {
                    code = (int16_t)(big - r + 64);
                    code = (int16_t)(code + (int16_t)((uint16_t)band << 7));
                    /* $1AB5A: one bit per corner holding the
                     * larger value. */
                    if (big == v1)
                        code = (int16_t)(code + 0x1000);
                    if (big == v2)
                        code = (int16_t)(code + 0x2000);
                    if (big == v3)
                        code = (int16_t)(code + 0x4000);
                    if (big == v0)
                        code = (int16_t)((uint16_t)code + 0x8000u);
                }
            }
        }

        wr_be16(at - 8, (uint16_t)sis_1abd4((int32_t)code));
    }
}

/* One visited cell. The stream advances whether or not the cell
 * was in range, which is why the advance sits outside the test. */
struct paint_ctx {
    uint32_t cells;
    /* ADDRESSES, NOT CURSORS, and that way round was measured. Held as
     * `const uint8_t *` these cost about 450 cycles PER CALL more than
     * the plain addresses they replaced: the inlined body wants the
     * cell block in an address register, and a second pointer live
     * across it pushes something onto the stack. Reaching the stream
     * byte through SIS_AT costs nothing on a board, where the cast
     * is not an instruction. */
    uint32_t stream;
    uint32_t cur;
    uint16_t base;
    uint16_t neg;
    int16_t col0;
    int16_t colN;
    int16_t row0;
    int16_t rowN;
    int16_t origin;
    int16_t skew;
    int16_t limit;
};

/* ALWAYS INLINE, and it is a cycle decision with a measurement behind
 * it. As a called function this saved five registers on entry -
 * `moveml %d2-%d4/%a2-%a3` - and restored them on exit, which with the
 * jsr, the argument pushes and the rts is about a hundred cycles PER
 * CELL VISITED. Most visits exit immediately, two branches in, because
 * the cell is out of the run's diagonal band: the full call was paid to
 * discover that. The ROM tests range inline and only works when it is
 * in range.
 *
 * The arithmetic said this was the whole gap before the change was
 * made: 14,442 cycles between the ROM and us, over about 144 cells in
 * a 12x12 run, is a hundred cycles a cell.
 *
 * The guard CANNOT simply be hoisted into the caller instead, which
 * was the first idea: c->cur advances once per cell VISITED, in range
 * or not, so a caller that skipped the call would have to advance the
 * stream itself and the routine would no longer own its own state. */
static __attribute__((always_inline)) inline void
paint_cell(struct paint_ctx *c, int16_t x, int16_t y)
{
    int32_t sum = (int32_t)x + (int32_t)y - (int32_t)c->origin;
    int16_t s = (int16_t)sum;

    if (s >= 0 && sum < (int32_t)c->limit) {
        int16_t r = (int16_t)((c->skew - x) + (int16_t)(s >> 1));

        if (r >= 0 && (int32_t)r < (int32_t)(22 - (sum & 1))) {
            uint8_t *at = SIS_AT(c->cells +
                                 (uint32_t)(((int32_t)r +
                                             (int32_t)((uint32_t)(uint16_t)sum *
                                                       22u)) * 8));
            // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
            int16_t v = (int16_t)(int8_t)*SIS_AT(c->cur);

            if (c->neg != 0)
                v = (int16_t)(-v);
            v = (int16_t)(c->base + (uint16_t)v);

            if (x == c->col0) {
                if (y == c->row0) {
                    wr_be16(at + 4, (uint16_t)v);
                } else if (y == c->rowN) {
                    wr_be16(at + 6, (uint16_t)v);
                } else {
                    wr_be16(at + 4, (uint16_t)v);
                    wr_be16(at + 6, (uint16_t)v);
                }
            } else if (x == c->colN) {
                if (y == c->row0) {
                    wr_be16(at + 2, (uint16_t)v);
                } else if (y == c->rowN) {
                    wr_be16(at, (uint16_t)v);
                } else {
                    wr_be16(at, (uint16_t)v);
                    wr_be16(at + 2, (uint16_t)v);
                }
            } else if (y == c->row0) {
                wr_be16(at + 2, (uint16_t)v);
                wr_be16(at + 4, (uint16_t)v);
            } else if (y == c->rowN) {
                wr_be16(at, (uint16_t)v);
                wr_be16(at + 6, (uint16_t)v);
            } else {
                wr_be16(at, (uint16_t)v);
                wr_be16(at + 2, (uint16_t)v);
                wr_be16(at + 4, (uint16_t)v);
                wr_be16(at + 6, (uint16_t)v);
            }
        }
    }

    c->cur++;
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    if ((int8_t)*SIS_AT(c->cur) == -128)
        c->cur = c->stream;
}

/* -O2 here too, and for the same measured reason: 0.99x to 0.89x
 * against the ROM. paint_cell is always_inline into this, so the
 * inlined body gets the same treatment - which is worth watching,
 * because an optimize attribute can change inlining decisions and this
 * routine's cost depends on that inline holding.
 *
 * DROPPING `mem` TOOK IT FROM 0.96x TO 0.88x, and this is the routine
 * that found the bug in how that was being measured. The old
 * min-over-min ratio called the change a REGRESSION, 0.83x to 0.92x,
 * because the ROM's cheapest call is its eighth and ours moved to its
 * twelfth: paired call by call it is faster on eleven of twelve and
 * 7% faster over all of them, 280,684 cycles to 260,246 against the
 * ROM's 296,606. ab_cycles.rhai carries the correction.
 *
 * The header words are read through one pointer and the cell block
 * through another; what did NOT pay was holding the stream cursor as a
 * pointer, which struct paint_ctx records. */
__attribute__((optimize("O2")))
void sis_1ad54(const struct sis_paint *p,
               const struct sis_level_strip *s,
               int16_t origin, int16_t skew, int16_t limit, int16_t last)
{
    /* THE ARGUMENT IS THE STRIP RECORD, which is what the four
     * "header words" always were: the ROM takes all eight reads as
     * displacements off one address register, and level.h declares
     * the eight bytes they land on. The first two words each split
     * into a signed byte and an unsigned one, which is why col0 and
     * row0 are separate fields rather than one word masked twice -
     * and `w3`, the fourth word, was only ever read for its low byte,
     * so it is the `mode` field and nothing else. */
    // NOLINTBEGIN(bugprone-signed-char-misuse,cert-str34-c)
    int16_t col0 = (int8_t)s->col0;
    int16_t cspan = (int8_t)s->cspan;
    int16_t top = (int8_t)s->top;
    // NOLINTEND(bugprone-signed-char-misuse,cert-str34-c)
    uint16_t row0 = s->row0;
    uint16_t rspan = s->rspan;
    uint16_t base = rd_be16(s->base);
    uint16_t mode = s->mode;
    uint16_t flags = (uint16_t)(((uint16_t)col0 & 1u) == 0 ? 1u : 0u);
    int16_t colN = (int16_t)((col0 - 1) + cspan);
    uint16_t rowN = (uint16_t)((row0 - 1u) + rspan);

    /* $1ADB8: the two spans added, bit 2. */
    if ((((int32_t)cspan + (int32_t)(int16_t)rspan) & 4) != 0)
        flags = (uint16_t)(flags | 2u);
    /* $1ADF2: word 2's bit 1 brings $10 and its bits 2 and 3. */
    if ((base & 2u) != 0)
        flags = (uint16_t)(flags | (uint16_t)((base & 0xCu) + 0x10u));
    if (((uint16_t)top & 0x80u) != 0)
        flags = (uint16_t)(flags | 0x80u);

    if (last != 0) {
        struct paint_ctx c;
        const uint8_t *stab;
        int16_t xstep;
        int16_t ystep;
        int16_t xbeg;
        int16_t xend;
        int16_t ybeg;
        int16_t yend;
        int16_t x;
        int16_t y;
        uint16_t dir = (uint16_t)(mode & 7u);

        /* The stream table is two loads deep from the header: the
         * cell names the header, the header names the table, and
         * the stream index picks a long out of it. */
        const struct sis_level_header *lvl =
            (const struct sis_level_header *)SIS_AT(at_u32(p->lvlrec));

        c.stream = rd_be32(
            SIS_AT(rd_be32(lvl->stream_tab) +
                   (uint32_t)(int32_t)(int16_t)((uint16_t)top & 0x1Fu) * 4u));
        c.cur = c.stream;
        c.cells = p->cells;
        c.base = base;
        c.neg = (uint16_t)(mode & 8u);
        c.col0 = col0;
        c.colN = colN;
        c.row0 = (int16_t)row0;
        c.rowN = (int16_t)rowN;
        c.origin = origin;
        c.skew = skew;
        c.limit = limit;

        stab = p->steps + (size_t)dir * 4u;
        xstep = (int16_t)rd_be16(stab);
        ystep = (int16_t)rd_be16(stab + 2u);

        /* Each step's sign picks which end of its axis to start
         * from, so the walk always moves toward the other end. */
        if (xstep < 0) {
            xend = (int16_t)(col0 - 1);
            xbeg = colN;
        } else {
            xend = (int16_t)(colN + 1);
            xbeg = col0;
        }
        if (ystep < 0) {
            yend = (int16_t)(row0 - 1u);
            ybeg = (int16_t)rowN;
        } else {
            yend = (int16_t)(rowN + 1u);
            ybeg = (int16_t)row0;
        }

        if (dir < 4u) {
            for (y = ybeg; y != yend; y = (int16_t)(y + ystep))
                for (x = xbeg; x != xend; x = (int16_t)(x + xstep))
                    paint_cell(&c, x, y);
        } else {
            for (x = xbeg; x != xend; x = (int16_t)(x + xstep))
                for (y = ybeg; y != yend; y = (int16_t)(y + ystep))
                    paint_cell(&c, x, y);
        }
    }

    /* $1B120: ceremony - the answer is discarded. */
    sis_stage_access(p->bank, SIS_ACCESS_SEQ,
                   (uint16_t)(((uint16_t)top & 0x60u) | flags));
}

/* Clear `longs` longs from `at`. Both clears in $1A444 are this
 * loop; only the count differs. */
static void clear_longs(uint32_t at, int32_t longs)
{
    int32_t i;

    for (i = 0; i < longs; i++)
        at_put32(at + (uint32_t)i * 4u, 0);
}

void sis_1a444(const struct sis_build *b)
{
    const struct sis_level_header *lvl = (const struct sis_level_header *)
        SIS_AT(at_u32(b->lvlrec));
    int16_t runs = (int16_t)rd_be16(lvl->strips);
    uint32_t cur = rd_be32(lvl->strip_bits);
    uint32_t refp = b->refs;
    uint16_t word = 0;
    int16_t top = -0x18;

    /* $1A470: the search table's far end is its base plus the
     * record's entry count, one entry back. sis_1abd4 reads both
     * ends out of the same named cell, so this is what bounds it. */
    wr_be32(sis_tsearch_bounds + 4,
            (rd_be32(sis_tsearch_bounds)
             + (uint32_t)((int32_t)(int16_t)rd_be16(lvl->search_count) * 2))
            - 2u);

    do {
        int16_t height = (int16_t)rd_be16(lvl->rows);
        int16_t rows = 0x18;
        const struct sis_level_strip *strip;
        int32_t i;

        top = (int16_t)(top + 0x18);

        /* $1A4B4 compares as longs and $1A4BE subtracts as a word. */
        if ((int32_t)top > (int32_t)height - 0x18)
            rows = (int16_t)(height - top);

        /* $1A4C4: $420 longs, which stops short of the block. */
        clear_longs(b->cells, 0x420);

        /* `strips` of these, on their own stride: the ROM's `addq.l
         * #8,A2` was the array step written by hand. */
        strip = (const struct sis_level_strip *)
            SIS_AT(rd_be32(lvl->strip_recs));

        /* $1A4D6: armed from a signed byte of the ROM table, indexed
         * by the level word. The table is a pointer now, so the index
         * is added to it rather than both being folded into one mem
         * offset. */
        sis_stage_access(b->bank, SIS_ACCESS_IDX,
                       (uint16_t)(int16_t)(int8_t)b->idxtab[
                           (int32_t)(int16_t)at_u16(SIS_LEVEL_ADDR)]);

        for (i = 0; i < (int32_t)runs; i++) {
            int16_t bit;

            *SIS_AT(b->beat) = (uint8_t)(at_b(b->beat) + 1u);

            /* $1A506: one word of bits covers sixteen runs. */
            if ((i & 15) == 0) {
                word = at_u16(cur);
                cur += 2u;
            }
            bit = (int16_t)(((int16_t)word >> (i & 15)) & 1);

            sis_1ad54(&b->paint, strip, (int16_t)(top + 0x15),
                      (int16_t)((int16_t)(top >> 1) + 0x15), rows, bit);
            ++strip;
        }

        /* $1A550: the patch list, pairs until a sentinel. */
        for (;;) {
            int32_t col, row;

            word = at_u16(cur);
            cur += 2u;
            if ((((int32_t)(int16_t)word) & 0xFFFE) == 0xFFFE)
                break;
            col = (int32_t)(int16_t)word & 0xFF;
            row = ((int32_t)(int16_t)word >> 8) & 0xFF;
            at_put16(b->cells + (uint32_t)((col + row * 0x16) * 8), at_u16(cur));
            cur += 2u;
        }

        /* $1A5A6: armed again, this time from RAM. */
        sis_stage_access(b->bank, SIS_ACCESS_IDX,
                         at_u16(SIS_ACCESS_IDX_ARG_ADDR));

        for (i = 0; i < (int32_t)rows; i++) {
            *SIS_AT(b->beat) = (uint8_t)(at_b(b->beat) + 1u);
            sis_1aa38(&b->tclass, i & 1,
                      (int32_t)(int16_t)at_u16(refp),
                      b->cells + (uint32_t)i * 0xB0u);
            refp += 2u;
        }

        /* $1A5FE: one call per PAIR of rows, the playfield offset
         * from the row table indexed by the band's own half-top. */
        for (i = 0; i < (int32_t)(int16_t)(rows >> 1); i++) {
            uint32_t off = (uint32_t)(int32_t)(int16_t)
                rd_be16(b->rowtab
                        + (size_t)((((int32_t)top >> 1) + i) * 2));

            sis_1a9cc(b->playfield + off,
                      b->cells + (uint32_t)i * 0x160u);
        }
    } while (word != 0xFFFFu);

    /* $1A642: and the tail clear covers all of it. */
    clear_longs(b->cells, (int32_t)(b->cellend - b->cells) / 4);
}

void sis_16ec6(const struct sis_levelctx *s,
               const struct sis_build *b)
{
    int16_t level = (int16_t)at_u16(s->level);
    const struct sis_level_header *lvl;

    /* $16ED6: the record pointer, indexed by four. Read through the
     * pointer rather than mem + offset, because a board's table is a
     * linker symbol - see the field's note in terrain.h. */
    at_put32(s->lvlrec, rd_be32(s->rectab + (size_t)((int32_t)level * 4)));

    /* $16EE8: and the first window word, indexed by two. */
    at_put16(SIS_ACCESS_IDX_ARG_ADDR,
             rd_be16(s->tab662 + (size_t)((int32_t)level * 2)));

    /* $16F02: armed with the word just published. */
    sis_stage_access(s->bank, SIS_ACCESS_IDX,
                     at_u16(SIS_ACCESS_IDX_ARG_ADDR));

    /* $16F0A: the fixed access takes the PREVIOUS argument - this call
     * rewrites it only below, so the fixed access runs one level
     * behind. */
    sis_stage_access(s->bank, SIS_ACCESS_FIXED,
                     at_u16(SIS_ACCESS_FIXED_ARG_ADDR));

    at_put16(SIS_ACCESS_FIXED_ARG_ADDR,
             rd_be16(s->tab664 + (size_t)((int32_t)level * 2)));

    /* $16F2C: on the board this reads $400474 and writes $400478,
     * which is where sis_1a444 then finds its reference words. */
    sis_18fd0();

    /* RE-READ THREE TIMES, as the ROM does: sis_1a444 between the
     * first two can move the cell, so the header pointer is loaded
     * again rather than held. */
    lvl = (const struct sis_level_header *)SIS_AT(at_u32(s->lvlrec));
    at_put32(s->srchbase, rd_be32(lvl->search_tab));

    sis_1a444(b);

    lvl = (const struct sis_level_header *)SIS_AT(at_u32(s->lvlrec));
    at_put32(s->total, (uint32_t)(int32_t)(int16_t)rd_be16(lvl->origin));

    /* $16F52: level 4 alone adds the header's origin_up. */
    if ((int16_t)at_u16(s->level) == 4) {
        lvl = (const struct sis_level_header *)SIS_AT(at_u32(s->lvlrec));
        at_put32(s->total,
                 (uint32_t)((int32_t)at_u32(s->total)
                            + (int32_t)(int16_t)rd_be16(lvl->origin_up)));
    }
}
