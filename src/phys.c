/* Marble physics and scroll core: quantize, publish, ground
 * query, height walker, direction init, and scroll tracker.
 * Slot words read big-endian so the host test and the 68010
 * agree; shifts on signed shorts round the 68010 way, which
 * gcc matches. The walker threads table state exactly like the
 * ROM: step rows of three shorts, word-granular scroll sums,
 * and byte-granular cache strides. */
#include "phys.h"

static uint16_t p_be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)((uint16_t)p[0] << 8) | p[1]);
}

static int16_t p_s16(const uint8_t *p)
{
    return (int16_t)p_be16(p);
}

static uint32_t p_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static int32_t slot_s32(const uint8_t *slot, unsigned off)
{
    return (int32_t)p_be32(slot + off);
}

void sis_quantize(struct sis_pstate *st)
{
    st->fx = (uint16_t)(st->x & 7);
    st->fy = (uint16_t)(st->y & 7);
    st->tx = (int16_t)(st->x >> 3);
    st->ty = (int16_t)(st->y >> 3);
    st->slope = st->fx <= st->fy ? 1 : 0;
}

void sis_walk(struct sis_pstate *st, const struct sis_wtables *t)
{
    const uint8_t *mem = t->mem;
    int srow = (int)st->tx + (int)st->ty - 0x14;
    unsigned u7 = (unsigned)srow;
    int sel = (int)(srow >> 1) + (0x15 - (int)st->tx);
    const uint8_t *stp = mem + ((u7 & 1u) ? t->stepB : t->stepA);
    const int16_t *psum = t->sums + (u7 & 0xFFFFu);
    int16_t *pc = st->cache;
    int k;

    for (k = 0; k < 4; ++k) {
        uint16_t u8 = (uint16_t)u7;

        if ((int16_t)u8 < 0 || (int16_t)u8 >= t->bound) {
            pc[0] = 0;
            pc[1] = 0;
            pc[2] = 0;
            pc[3] = 0;
        } else {
            int s3 = sel + ((u7 & 1u) ? 0x16 : 0);
            uint8_t b0 = mem[t->ed0a + (unsigned)s3];
            int16_t w1 = p_s16(mem + t->eb3a + (u8 & 0xFEu));
            uint32_t addr = t->wbase + (uint32_t)b0 +
                (uint32_t)(int32_t)w1;
            unsigned sh = mem[t->ed36 + (unsigned)s3] & 0x3Fu;
            uint16_t u4 =
                p_be16(mem + t->tiles + ((p_be32(mem + addr) >> sh) &
                                         0x7FEu));

            for (;;) {
                if (u4 >= 0x1000u) {
                    break;
                }
                if (u4 < 0x0800u) {
                    if (u4 == 0) {
                        pc[0] = 0;
                        pc[1] = 0;
                        pc[2] = 0;
                        pc[3] = 0;
                    } else {
                        const uint8_t *pb = mem + t->terrain + u4;
                        int16_t sc = (int16_t)(*psum - 0x80);

                        pc[0] = pb[0] ? (int16_t)(sc + pb[0]) : 0;
                        pc[1] = pb[1] ? (int16_t)(sc + pb[1]) : 0;
                        pc[2] = pb[2] ? (int16_t)(sc + pb[2]) : 0;
                        pc[3] = pb[3] ? (int16_t)(sc + pb[3]) : 0;
                    }
                    goto next;
                }
                u4 = p_be16(mem + t->chain + (u4 & 0x7FEu));
            }
            if (u4 < 0xF000u) {
                int16_t sc =
                    (int16_t)(*psum + ((int)(u4 & 0x7Fu) - 0x40));
                int16_t bs =
                    p_s16(mem + t->ed62 + ((u4 >> 6) & 0x3Eu));
                int16_t s5 = bs == 0x1000 ? 0 : (int16_t)(sc - bs);

                pc[0] = (u4 & 0x1000u) ? sc : s5;
                pc[1] = (u4 & 0x2000u) ? sc : s5;
                pc[2] = (u4 & 0x4000u) ? sc : s5;
                pc[3] = (u4 & 0x8000u) ? sc : s5;
            } else {
                int16_t sc =
                    (int16_t)(*psum + ((int)(u4 & 0x7Fu) - 0x40));

                pc[0] = sc;
                pc[1] = sc;
                pc[2] = sc;
                pc[3] = sc;
            }
        }
    next:
        sel += p_s16(stp);
        u7 = (uint16_t)((uint16_t)p_s16(stp + 2) + u8);
        psum += p_s16(stp + 2);
        pc = (int16_t *)((uint8_t *)pc + p_s16(stp + 4) + 8);
        stp += 6;
    }
}

int sis_publish(uint8_t *slot, struct sis_pstate *st,
                const struct sis_wtables *t)
{
    int16_t otx = st->tx;
    int16_t oty = st->ty;

    st->x = p_s16(slot + 0x0C);
    st->y = p_s16(slot + 0x10);
    st->z = p_s16(slot + 0x14);
    sis_quantize(st);
    if (otx != st->tx || oty != st->ty) {
        sis_walk(st, t);
        return 1;
    }
    return 0;
}

int32_t sis_ground(struct sis_pstate *st, int rebuild,
                   const struct sis_wtables *t)
{
    int16_t *c = st->cache;

    if (rebuild) {
        sis_walk(st, t);
    }
    if (!st->slope) {
        st->g4 = (int16_t)(c[8] - c[13]);
        st->g6 = (int16_t)(c[7] - c[8]);
    } else {
        st->g4 = (int16_t)(c[7] - c[2]);
        st->g6 = (int16_t)(c[2] - c[13]);
    }
    return (int32_t)((int32_t)st->g4 * (int32_t)st->fx +
                     (int32_t)st->g6 * (int32_t)st->fy) *
            0x2000 +
        (int32_t)c[13] * 0x10000;
}

void sis_windrose(uint8_t *slot, const int8_t *d4,
                  const int8_t *d5)
{
    int i;

    slot[0xCA] = 0;
    for (i = 0; i < 8; ++i) {
        int16_t a = (int16_t)((int16_t)d4[i] << 11);
        int16_t b = (int16_t)((int16_t)d5[i] << 11);

        slot[0x74 + (unsigned)i * 2u] = (uint8_t)(a >> 8);
        slot[0x75 + (unsigned)i * 2u] = (uint8_t)a;
        slot[0x84 + (unsigned)i * 2u] = (uint8_t)(b >> 8);
        slot[0x85 + (unsigned)i * 2u] = (uint8_t)b;
        slot[0x94 + (unsigned)i * 2u] = 0;
        slot[0x95 + (unsigned)i * 2u] = 0;
    }
}

void sis_scroll(uint8_t *slot, int flag, struct sis_pstate *st,
                int16_t ref, const struct sis_wtables *t)
{
    int16_t v5;
    int mode;
    int16_t hi;
    int16_t lo;
    int32_t sv;

    if (flag) {
        st->tx = -1;
        st->ty = -1;
    }
    sis_publish(slot, st, t);
    v5 = p_s16(slot + 0x14);
    mode = slot[0x16];
    if ((mode == '/' || mode == '0' || mode == '1') &&
        (st->x & 1) != 0) {
        int32_t v0 = slot_s32(slot, 0);

        if (v0 < 0) {
            v0 = -v0;
        }
        if (v0 > 0x4000) {
            v5 += 2;
        }
    }
    hi = (int16_t)((int32_t)st->y - (int32_t)st->x + 0x88);
    lo = (int16_t)((int32_t)v5 + (int32_t)ref + 0x54 -
                   (((int32_t)st->y + (int32_t)st->x) >> 1));
    sv = ((int32_t)hi << 16) | (uint16_t)lo;
    if (sv != slot_s32(slot, 0x1E) && sv != slot_s32(slot, 0x22)) {
        slot[0x26] = slot[0x22];
        slot[0x27] = slot[0x23];
        slot[0x28] = slot[0x24];
        slot[0x29] = slot[0x25];
        slot[0x22] = slot[0x1E];
        slot[0x23] = slot[0x1F];
        slot[0x24] = slot[0x20];
        slot[0x25] = slot[0x21];
        slot[0x1E] = (uint8_t)(sv >> 24);
        slot[0x1F] = (uint8_t)(sv >> 16);
        slot[0x20] = (uint8_t)(sv >> 8);
        slot[0x21] = (uint8_t)sv;
    }
}
