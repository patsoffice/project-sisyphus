/* The terrain chain behind $16EC6. */
#include "terrain.h"

#include "membus.h"

/* ROR.L by a count the ROM always keeps under 32. */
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

void sis_stage_bank(struct sis_bankreq *stage, uint32_t entry,
                    uint16_t arg)
{
    stage->entry = entry;
    stage->arg = arg;
    stage->n++;
}

void sis_1a9cc(uint8_t *mem, uint32_t dst, uint32_t src)
{
    unsigned int pass;

    for (pass = 0; ; pass++) {
        uint32_t d0;
        uint32_t d1;

        /* $1A9D8 to $1A9F4: the first long. */
        d1 = (uint16_t)(rd_w(mem, src) << 6);
        d0 = ror32(rd_w(mem, src + 8u), 4);
        d0 = orw(d0, (uint16_t)d1);
        d0 = swap32(d0);
        d1 = (uint16_t)(rd_w(mem, src + 0x10u) << 2);
        d0 = orw(d0, (uint16_t)d1);
        /* $1A9F0 is an or.b, so only the low byte. */
        d0 = (d0 & 0xFFFFFF00u) |
            (uint8_t)((uint8_t)d0 | mem[src + 0x18u]);
        wr_l(mem, dst, d0);
        dst += 4u;

        /* $1A9F6: tested here, after that long, so the sixth pass
         * stops with only four bytes written. */
        if (pass == 5u)
            return;

        /* $1A9FE to $1AA22: the second long. */
        d1 = (uint16_t)(rd_w(mem, src + 0x18u) << 8);
        d0 = ror32(rd_w(mem, src + 0x20u), 2);
        d0 = orw(d0, (uint16_t)d1);
        d0 = swap32(d0);
        d1 = (uint16_t)(rd_w(mem, src + 0x28u) << 4);
        d0 = orw(d0, (uint16_t)d1);
        /* $1AA1E rotates all 32 bits of a freshly zero-extended
         * word, and both halves of the result are used: the low
         * one here and the high one after the swap below. */
        d1 = ror32(rd_w(mem, src + 0x30u), 6);
        d0 = orw(d0, (uint16_t)d1);
        wr_l(mem, dst, d0);
        dst += 4u;

        /* $1AA24 to $1AA2A: the trailing word carries what the
         * rotate pushed into the high half. */
        d1 = swap32(d1);
        d1 = orw(d1, rd_w(mem, src + 0x38u));
        wr_w(mem, dst, (uint16_t)d1);
        dst += 2u;

        src += 0x40u;
    }
}

int32_t sis_1abd4(const uint8_t *mem, const struct sis_tsearch *t,
                  int32_t key)
{
    uint32_t base = rd_l(mem, t->base);
    uint32_t last = rd_l(mem, t->end);
    uint32_t cur = base;
    uint32_t step = 1024u;
    uint16_t k = (uint16_t)key;

    for (;;) {
        uint16_t v = rd_w(mem, cur);

        /* $1ABEE is cmp.w then bcc, so the ordering is UNSIGNED. */
        if (k < v)
            cur -= step;
        else if (k == v)
            return (int32_t)((cur - base) >> 1);
        else
            cur += step;

        /* $1AC06: the high bound is tested first, and when it
         * fires the low one is skipped. */
        if (cur > last)
            cur = last;
        else if (cur < base)
            cur = base;

        /* $1AC14. Reaching zero is what makes an absent key spin
         * for ever - see the header. */
        step >>= 1;
    }
}

/* The general path: rebase the non-zero corners, pack them, and
 * walk the key table for the result. $1AB7C. */
static int16_t tclass_general(const uint8_t *mem, const struct sis_tclass *t,
                              int16_t ref, int16_t v0, int16_t v1,
                              int16_t v2, int16_t v3)
{
    int16_t adj = (int16_t)(128 - ref);
    uint32_t key;
    uint32_t base;
    uint32_t at;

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
    base = rd_l(mem, rd_l(mem, t->keyptr));
    at = base;
    for (;;) {
        uint32_t here = rd_l(mem, at);

        at += 4u;
        if (here == 0xFFFFFFFFu)
            break;
        if (rd_l(mem, at) == key)
            break;
    }
    return (int16_t)(uint16_t)(at - base);
}

void sis_1aa38(uint8_t *mem, const struct sis_tclass *t, int32_t flag,
               int32_t ref, uint32_t groups)
{
    int16_t r = (int16_t)ref;
    uint32_t at = groups;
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
            wr_w(mem, at, 0);
            return;
        }

        v0 = (int16_t)rd_w(mem, at);
        v1 = (int16_t)rd_w(mem, at + 2u);
        v2 = (int16_t)rd_w(mem, at + 4u);
        v3 = (int16_t)rd_w(mem, at + 6u);
        at += 8u;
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
            code = tclass_general(mem, t, r, v0, v1, v2, v3);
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
                code = tclass_general(mem, t, r, v0, v1, v2, v3);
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
                    band = (int16_t)rd_w(mem, t->difftab +
                                         (uint32_t)(uint16_t)diff * 2u);
                }

                if (band < 0) {
                    code = tclass_general(mem, t, r, v0, v1, v2, v3);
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

        wr_w(mem, at - 8u,
             (uint16_t)sis_1abd4(mem, &t->search, (int32_t)code));
    }
}
