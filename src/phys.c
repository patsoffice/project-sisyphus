/* Marble physics and scroll core: quantize, publish, ground
 * query, height walker, direction init, and scroll tracker.
 * Slot words read big-endian so the host test and the 68010
 * agree; shifts on signed shorts round the 68010 way, which
 * gcc matches. The walker threads table state exactly like the
 * ROM: step rows of three shorts, word-granular scroll sums,
 * and byte-granular cache strides. */
#include <stddef.h>

#include "phys.h"
#include "records.h"

#include "membus.h"
#include "interp.h"
#include "memmap.h"

/* Thin wrappers over src/membus.h, matching the moves in t6g,
 * dchain, slots, respawn, script, bios, text and tile: the byte
 * assembly used to opt this TU out of SIS_NATIVE_MEMBUS at every
 * one of its 43 call sites. Names stay so the diff stays
 * reviewable.
 *
 * The POINTER forms, as slots.c and tile.c use, because everything
 * here holds a pointer rather than a base and an offset - a record,
 * a slot, a cursor - so the pointer form is what audits the true
 * address. The base-plus-offset forms would have inspected the
 * small offset instead. */
static inline uint16_t p_be16(const uint8_t *p)
{
    return rd_be16(p);
}

static int16_t p_s16(const uint8_t *p)
{
    return (int16_t)p_be16(p);
}

static inline uint32_t p_be32(const uint8_t *p)
{
    return rd_be32(p);
}

static int32_t slot_s32(const uint8_t *slot, unsigned off)
{
    return (int32_t)p_be32(slot + off);
}

static inline void slot_put16(uint8_t *slot, unsigned off, uint16_t v)
{
    wr_be16(slot + off, v);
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
    /* False positive: sis_ground only calls here when rebuild is
     * set, so the NULL-table call never reaches this line
     * (2al verdict). */
    // cppcheck-suppress ctunullpointer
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
            uint32_t addr = t->wbase + (uint32_t)(b0 + w1);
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

                        pc[0] = (int16_t)(pb[0] ? (int16_t)(sc + pb[0]) : 0);
                        pc[1] = (int16_t)(pb[1] ? (int16_t)(sc + pb[1]) : 0);
                        pc[2] = (int16_t)(pb[2] ? (int16_t)(sc + pb[2]) : 0);
                        pc[3] = (int16_t)(pb[3] ? (int16_t)(sc + pb[3]) : 0);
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
                int16_t s5 = (int16_t)(bs == 0x1000 ? 0 : (int16_t)(sc - bs));

                pc[0] = (int16_t)((u4 & 0x1000u) ? sc : s5);
                pc[1] = (int16_t)((u4 & 0x2000u) ? sc : s5);
                pc[2] = (int16_t)((u4 & 0x4000u) ? sc : s5);
                pc[3] = (int16_t)((u4 & 0x8000u) ? sc : s5);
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
        /* Step offsets are even: script words are 2-byte
         * aligned and 8 is even, so the cursor stays
         * aligned (an odd step would fault the 68010). */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
        pc = (int16_t *)((uint8_t *)pc + p_s16(stp + 4) + 8);
#pragma GCC diagnostic pop
        stp += 6;
    }
}

int sis_publish(const uint8_t *slot, struct sis_pstate *st,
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
    const int16_t *c = st->cache;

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

/* $25B40: seed the windrose. Clear the selector, then fill the x
 * and y component arrays from the two ROM tables and zero the z -
 * eight words each, so the rose starts flat and $1771E's rotation
 * tilts it.
 *
 * THE SIGN EXTENSION IS THE PART A PORT DROPS. Each table byte has
 * to arrive NEGATIVE before the shift, not after: an entry with bit
 * 4 set is a negative component, and shifting an unsigned byte left
 * eleven loses that. slots.h's header flagged it and the cast chain
 * below is what keeps it. */
void sis_windrose(struct sis_player_rec *slot, const int8_t *d4,
                  const int8_t *d5)
{
    int i;

    slot->rose_sel = 0;
    for (i = 0; i < 8; ++i) {
        int16_t a = (int16_t)((int16_t)d4[i] << 11);
        int16_t b = (int16_t)((int16_t)d5[i] << 11);
        unsigned int o = (unsigned int)i * 2u;

        wr_be16(slot->rose_x + o, (uint16_t)a);
        wr_be16(slot->rose_y + o, (uint16_t)b);
        wr_be16(slot->rose_z + o, 0);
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

        /* slot_s32 spans the full int32 range, so negatives
         * reach here; cppcheck's unsigned p_be32 model
         * rules them out. */
        // cppcheck-suppress knownConditionTrueFalse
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

/* Sight-image readers (same big-endian layout as the p_ set). */
static uint16_t sight_u16(const uint8_t *p)
{
    return p_be16(p);
}

static uint32_t sight_u32(const uint8_t *p)
{
    return p_be32(p);
}

static void emit3(uint8_t **cur, uint16_t a, uint16_t b, uint16_t c)
{
    uint8_t *p = *cur;

    /* Three consecutive WORDS, not six loose bytes, which is why
     * this maps onto the membus form at all. */
    wr_be16(p, a);
    wr_be16(p + 2, b);
    wr_be16(p + 4, c);
    *cur = p + 6;
}

int16_t sis_height(const struct sis_sight *t, uint16_t x,
                   int16_t row, int flag, int parity)
{
    const uint8_t *mem = t->mem;
    int s5;
    int s3;
    uint8_t b0;
    int16_t w1;
    uint32_t addr;
    unsigned sh;
    uint16_t v;

    /* $17806, the guard at FUN_000177F8's entry: `moveal
     * $400474,%a0` then `cmpw %a0@(24),%d2`, returning 0 when the
     * argument is not below that word. The bound is a field of the
     * level record, so it is read through `lvl` rather than
     * carried - with no record it reads whatever is at $18, which
     * is the dereference of nothing and the right answer for a
     * board with no terrain. */
    if ((int16_t)x >= p_s16(mem + t->lvl + 0x18u)) {
        return 0;
    }
    s5 = (t->s98a + row) >> 1;
    s3 = s5 + 2 + ((x & 1u) ? 0x16 : 0);
    b0 = mem[t->hed0a + (unsigned)s3];
    w1 = p_s16(mem + t->heb3a + (x & 0xFEu));
    addr = t->wbase + (uint32_t)(b0 + w1);
    sh = mem[t->hed36 + (unsigned)s3] & 0x3Fu;
    v = p_be16(mem + t->tiles + ((p_be32(mem + addr) >> sh) & 0x7FEu));
    for (;;) {
        if (v & 0xF000u) {
            break;
        }
        if ((v & 0x0FFFu) == 0) {
            return 0;
        }
        if (!(v & 0x0800u)) {
            unsigned i = (unsigned)(parity + flag) * 8u;
            uint8_t b1 = mem[sight_u32(mem + t->h417e + i) + v + t->terrain];
            uint8_t b2 = mem[sight_u32(mem + t->h4182 + i) + v + t->terrain];

            if (b1 < b2) {
                b1 = b2;
            }
            if (b1 == 0) {
                return 0;
            }
            return (int16_t)(t->sums[x] + (int16_t)b1 - 0x80);
        }
        v = p_be16(mem + t->chain + (v & 0x7FEu));
    }
    if ((p_be16(mem + t->h4176 + (size_t)((unsigned)(parity + flag) * 2u)) & v &
         0xF000u) != 0) {
        return (int16_t)(t->sums[x] + (int16_t)(v & 0xFF7Fu) - 0x40);
    }
    {
        int16_t bs = p_s16(mem + t->hed62 + ((v & 0xF80u) >> 6));

        if (bs != 0x1000) {
            return (int16_t)(t->sums[x] +
                             (((int16_t)(v & 0xFF7Fu)) - 0x40) - bs);
        }
    }
    return 0;
}

/* $264AA's own two state cells, both ROM immediates in its prologue:
 * $264BA loads the cursor's address into A3 and $264C0 stores the
 * parity cell's address into the frame. Neither has a map cell. */
#define SIS_SIGHT_CUR_ADDR 0x40074Eu
#define SIS_SIGHT_PARITY_ADDR 0x400988u

/* `struct sis_sstate *st` STOOD HERE AND WAS A PORT INVENTION TWICE
 * OVER, which is why it is a local now and not a parameter.
 *
 * ITS `cur` FIELD WAS WRITE-ONLY. Nothing in this file ever read it:
 * the working pointer is the `cur` local below and the cell at $40074E
 * takes it through SIS_OFF, so the field recorded a value no code
 * consulted. Three callers set it to NULL and one copied it.
 *
 * AND NO CALLER NEEDS TO CARRY THE PARITY. The ROM has no such object
 * - $264C0 puts $400988's address in the frame and works through it -
 * and the carried value is never read on either side, because both
 * recompute `(l6 ^ r) & 1` at the top of the row ($26902, and the
 * assignment below) before any use. A fresh local and a carried cell
 * are therefore indistinguishable to the game, which is what makes
 * dropping the parameter a no-op rather than a change.
 *
 * STILL WRITE-THROUGH, AND THAT IS DELIBERATE. Both stores to the
 * cells stay, because $19E42's row proved they belong in RAM. What
 * does NOT happen is a read back: seeding the parity from $400988 at
 * entry was tried and rejected, and the note at the store below has
 * the reason - a cell the port only writes cannot confound a probe
 * through it, and one it reads can. */
void sis_sight(uint8_t *slot, int kind, const uint8_t *rec,
               const struct sis_sight *t)
{
    const uint8_t *mem = t->mem;
    int parity = 0;
    uint8_t *cur;
    int count;
    int s7base;
    int16_t s8;
    int16_t local_c;
    int32_t sx;
    int32_t sy;
    uint16_t u4;
    uint16_t u5;
    uint16_t u13;
    const int8_t *rowtbl;
    int r;
    uint16_t l1e = 0;

    if (kind < 2) {
        cur = slot + 0x38;
    } else if (kind == 2) {
        cur = slot + 0x2C;
    } else {
        cur = (uint8_t *)rec + 0x26;
    }
    count = kind > 2 ? 3 : 5;
    /* THE CURSOR IS A RAM CELL, not a register: $264BA loads $40074E
     * into A3 and $264D4, $264E4 and $264EC each store the chosen
     * destination through it. Holding it only in a local left those
     * four bytes unwritten, which is half of what a planted $19E42
     * disagreed with the ROM about. */
    at_put32(SIS_SIGHT_CUR_ADDR, SIS_OFF(cur));
    /* NOT SEEDED FROM THE CELL, and that was tried. Reading $400988
     * into parity at entry is arguably the faithful thing - the ROM
     * has no local, $264C0 puts that cell's address in the frame and
     * nothing initialises it - but it closed nothing, and it makes the
     * cell an INPUT, which cost a diagnosis: probing the write sequence
     * by writing marker values into it then fed those markers back as
     * the next call's parity, and the row window moved between runs
     * because of it. A cell the port only ever writes cannot confound a
     * probe through it; one it reads can. */
    /* ONE WORD PER ENTRY, STEPPING SIX, and the ROM says so at $264F6:
     * `clr.w (A0)` then `addq.l #6,A0`. emit3(&cur, 0, 0, 0) cleared
     * all THREE words of each triple, which wrote the 2nd and 3rd of
     * each - bytes the ROM never touches, and what a planted $19E42
     * disagreed with it about.
     *
     * STILL ADVANCING `cur`, and that was checked rather than assumed:
     * the ROM's zero loop leaves A0 past the run too, and the emits
     * below continue from there. Zeroing through a COPY and leaving
     * `cur` at the start was tried first and took every emit row in
     * test_sight to zero, which is the port telling you the same
     * thing. */
    for (r = 0; r < count; ++r) {
        wr_be16(cur, 0);
        cur += 6;
    }
    if (kind == 0) {
        uint8_t mode = slot[0x1A];

        if (slot[0x58] != 0 && slot[0x59] != 0xFF &&
            slot[0x58] != 0x0A && mode != 9 && mode != 0x0B &&
            mode != 0x0A) {
            slot[0x1C] = 0;
            return;
        }
        if (mode == 4 || mode == 6 || mode == 0x0A) {
            return;
        }
    }
    if (kind < 2) {
        uint8_t mode = slot[0x1A];

        local_c = (int16_t)((uint32_t)slot_s32(slot, 0x1E) &
                            0xFFFFu);
        s8 = (int16_t)(slot_s32(slot, 0x1E) >> 16);
        count = 3;
        s7base = 0x0E;
        if (kind == 0 &&
            (mode == 1 || mode == 2 || mode == 5 || mode == 9)) {
            count = 5;
            s7base = 0x20;
        }
    } else if (kind == 2) {
        uint32_t ref = sight_u32(slot + 0x58);
        const uint8_t *pc = mem + sight_u32(mem + ref);

        count = 3;
        if (pc[2] > 2) {
            count = 5;
        }
        s7base = (int16_t)((int8_t)pc[3] << 3);
        s8 = (int16_t)(p_s16(slot + 0x28) + (int16_t)(int8_t)*pc);
        local_c = (int16_t)(p_s16(slot + 0x2A) + (int16_t)(int8_t)pc[1]);
    } else {
        count = 3;
        s7base = 0x10;
        s8 = (int16_t)(p_s16(rec + 0x20) + 3);
        local_c = (int16_t)(p_s16(rec + 0x22) - 8);
    }
    sx = slot_s32(slot, 0x0C);
    sy = slot_s32(slot, 0x10);
    {
        int s7 = (int)local_c + s7base;
        int32_t x19 = sx >> 19;
        int32_t y19 = sy >> 19;
        int32_t xysum =
            (int32_t)((uint32_t)sx + (uint32_t)sy) >> 19;

        u4 = (uint16_t)((int16_t)x19 + (int16_t)y19 - 0x15);
        u5 = (uint16_t)((int16_t)xysum - 0x15);
        u13 = (uint16_t)((uint16_t)s8 >> 3);
        if (kind == 2) {
            u13 = (uint16_t)(u13 + (count == 3 ? 1 : 2));
        }
        if (u4 == u5) {
            rowtbl = (const int8_t *)(mem + t->eaba);
            if (((u4 ^ u13) & 1u) != 0) {
                rowtbl = (const int8_t *)(mem + t->eabf);
            }
        } else {
            rowtbl = (const int8_t *)(mem + t->eac4);
        }
        if (count == 3) {
            ++rowtbl;
            u13 = (uint16_t)(u13 - 1);
        } else {
            u13 = (uint16_t)(u13 - 2);
        }
        if ((int16_t)u13 < 0) {
            count += (int16_t)u13;
            rowtbl += -(int16_t)u13;
            u13 = 0;
        } else if ((int16_t)u13 + count > 0x24) {
            count = 0x24 - (int16_t)u13;
        }
        {
            const uint8_t *mrow =
                mem + t->lvl + t->var45c + 0x2Au +
                (uint16_t)(u13 << 2);
            int16_t s19;

            r = (int16_t)u13;
            for (;;) {
                uint16_t l6;
                uint32_t mlong;

                if ((int16_t)(u13 + (uint16_t)count) <= (int16_t)r) {
                    if (kind < 2 &&
                        (l1e == (uint16_t)((1u << count) - 1u) ||
                         (kind == 0 && count == 5 &&
                          (l1e & 0x0Eu) == 0x0Eu))) {
                        slot[0x1C] = 0;
                    }
                    return;
                }
                l6 = (uint16_t)(u4 + (int16_t)*rowtbl);
                mrow += 4;
                if ((int16_t)l6 < 0) {
                    l6 = 0;
                }
                if (kind < 2) {
                    const uint8_t *rows =
                        mem + sight_u32(mem + t->ea2a +
                                        (size_t)((uint32_t)r * 4u));
                    int16_t tidx =
                        p_s16(rows + (size_t)((uint32_t)t->opt394 * 2u));

                    if (tidx != 0) {
                        const uint8_t *p =
                            rows + (size_t)((uint16_t)tidx * 2u);

                        for (;;) {
                            uint16_t u11 = sight_u16(p);
                            int16_t y9;
                            uint16_t u16;
                            int i15;

                            if (u11 == 0xFFFFu) {
                                break;
                            }
                            if (l6 > u11) {
                                p += 10;
                                continue;
                            }
                            y9 = (int16_t)sight_u16(p + 2);
                            if (l6 < (uint16_t)(u11 - y9)) {
                                break;
                            }
                            u16 = sight_u16(p + 4);
                            i15 = (int)s8 +
                                (int)sight_u16(p + 6);
                            if ((int16_t)u16 < 0 ||
                                (int16_t)u16 > 7) {
                                if (u16 == 8) {
                                    if (s7 <= i15) {
                                        goto next;
                                    }
                                } else if ((int16_t)u16 < 1) {
                                    if (u16 == 0xFFFEu) {
                                        if ((int32_t)sight_u16(p + 8) <=
                                            (slot_s32(slot, 0x14) >> 16)) {
                                            goto next;
                                        }
                                        goto fallback;
                                    }
                                    if (l6 == u11 && u5 == u11) {
                                        goto next;
                                    }
                                }
                            } else if ((int)local_c - (int)(int16_t)u16 <=
                                       i15) {
                                goto fallback;
                            } else {
                                emit3(&cur, sight_u16(p + 8),
                                      (uint16_t)((uint16_t)r << 3),
                                      (uint16_t)i15);
                                goto next;
                            }
                            p += 10;
                        }
                    }
                }
                mlong = sight_u32(mrow);
                {
                    uint16_t u11 = (uint16_t)(l6 & 7u);
                    const uint8_t *pb =
                        mem + mlong + (l6 >> 3);
                    const uint8_t *pb3 = pb;
                    uint16_t u16;

                    l6 = (uint16_t)(l6 & 0xFFF8u);
                    u11 = (uint16_t)(*pb &
                                     mem[t->eaca + u11]);
                    if (u11 == 0) {
                        do {
                            ++pb;
                        } while (*pb == 0);
                        u11 = *pb;
                        l6 = (uint16_t)(l6 +
                                                 (uint16_t)(pb - pb3) *
                                                 8u);
                    }
                    for (u16 = 1; !(u16 & u11);
                         u16 = (uint16_t)(u16 << 1)) {
                        l6 = (uint16_t)(l6 + 1u);
                    }
                    parity = (int)((l6 ^ (uint16_t)r) & 1u);
                    /* THE PARITY IS A RAM CELL TOO - $264C0 puts
                     * $400988's address in the frame and the ROM works
                     * through it, so every change to it lands in RAM.
                     * `parity` stays the working copy; this keeps
                     * the cell in step with it.
                     *
                     * A LONG, AND THE BOARD SAID SO: written as a word
                     * first, the row still differed on three bytes -
                     * the ROM writing $400989 where ours wrote nothing
                     * and $40098B where ours put the 1. Four bytes at
                     * $400988 with the value in the last of them is a
                     * long, which is also what `int parity` is. */
                    at_put32(SIS_SIGHT_PARITY_ADDR,
                             (uint32_t)parity);
                    s19 = (int16_t)((int16_t)l6 * 4 - t->scroll);
                }
                {
                    int16_t h = (int16_t)(sis_height(t, l6, (int16_t)r, 0,
                                                      parity) - s19);

                    if (s7 + 0x10 < (int)h) {
                        goto fallback;
                    }
                    /* THIS TEST IS WHERE $19E42's LAST BYTE LIVES: our
                     * side never enters the arm, where the ROM's
                     * $26972 BLT falls through on all three rows. That
                     * much is counted, not reasoned - see
                     * oracle_effects.rhai.
                     *
                     * THE ROM'S SIDE IS MEASURED. Stepping its planted
                     * call to $26600 and $26970: A1 is the record
                     * itself ($401A68), w(+$20) is $00D0 and w(+$22)
                     * $0146, giving local_c 318 and h 310, and the arm
                     * is taken all three rows.
                     *
                     * OURS IS NOT YET COMPARABLE, and that is the trap
                     * to avoid repeating. Probed values of local_c 267
                     * and h -448 were read at the effects oracle's
                     * probe 3, which counts only calls that WRITE - a
                     * different call instance in a different game
                     * state. Setting them beside the ROM's as though
                     * paired is what produced a "both operands differ"
                     * reading that the oracle contradicts: it reports
                     * only $40098B, so rec+$22 AGREES, so the packs
                     * agree, so 267 was simply measured somewhere else.
                     *
                     * THE FORMULAS ARE RIGHT either way - $265FE..
                     * $26612 is count 3, s7base $10, s8 = w(rec+$20)+3,
                     * local_c = w(rec+$22)-8, exactly the kind-3 block
                     * above.
                     *
                     * NEXT: take both operands from ONE snapshot, the
                     * way the oracle takes its writes. Anything else
                     * compares two moments. project-sisyphus-zuc7. */
                    if ((int)local_c - 0x10 <= (int)h) {
                        int16_t h2;
                        int i15;

                        /* THE TOGGLE BELONGS HERE, unconditionally, and
                         * the ROM is unambiguous: $26972's BLT is this
                         * very test, and $26976 through $2697C flip the
                         * parity through the frame pointer immediately
                         * after it, before anything else. The port had
                         * it two conditions deeper, inside the
                         * `local_c < i15` arm and past the fallback
                         * test, so on any row that took neither it
                         * never happened.
                         *
                         * AND IT FEEDS THE SECOND HEIGHT CALL. $26982
                         * computes h2 AFTER the flip, so the ROM passes
                         * the TOGGLED parity where the port passed the
                         * old one.
                         *
                         * IT DID NOT MOVE $19E42's REMAINING BYTE, and
                         * that is worth recording: this was changed
                         * expecting to close $40098B holding 1 against
                         * the ROM's 0, and the row reported the same
                         * byte on the same probes afterwards. The ROM's
                         * instruction order is what justifies this, not
                         * the probe.
                         *
                         * $2697E's `addq.w #4` raises s19 itself rather
                         * than the port's inline `s19 + 4`, which is the
                         * same arithmetic here and is spelled the ROM's
                         * way so the two read alike. */
                        parity ^= 1;
                        at_put32(SIS_SIGHT_PARITY_ADDR,
                                 (uint32_t)parity);
                        h2 = sis_height(t, (uint16_t)(l6 + 1u),
                                        (int16_t)r, 2, parity);
                        i15 = (int)h2 - ((int)s19 + 4);

                        if ((int)local_c < i15 ||
                            (int)local_c < (int)h) {
                            if (s7 <= i15 && s7 <= (int)h) {
                                goto fallback;
                            }
                            {
                                int16_t le = h;
                                int16_t se = (int16_t)i15;

                                /* The flip happened on entry, where the
                                 * ROM puts it - see the note above.
                                 * This arm only READS it. */
                                if (parity == 0) {
                                    le = (int16_t)i15;
                                    se = h;
                                }
                                if (se < le) {
                                    uint16_t d =
                                        (uint16_t)(le - se);

                                    emit3(&cur,
                                          (uint16_t)(sight_u16(mem + t->ead2 +
                                                                        (size_t)(d * 2u)) +
                                                     0x8000u),
                                          (uint16_t)((uint16_t)r << 3),
                                          (uint16_t)((int)se +
                                                     sight_u16(mem + t->eaf4 +
                                                                         (size_t)(d * 2u))));
                                } else {
                                    uint16_t d =
                                        (uint16_t)(se - le);

                                    emit3(&cur,
                                          sight_u16(mem + t->ead2 +
                                                              (size_t)(d * 2u)),
                                          (uint16_t)((uint16_t)r << 3),
                                          (uint16_t)((int)le +
                                                     sight_u16(mem + t->eaf4 +
                                                                         (size_t)(d * 2u))));
                                }
                            }
                        }
                    }
                    goto next;
                fallback:
                    l1e = (uint16_t)(l1e |
                                     (uint16_t)(1u << (((uint16_t)r -
                                                        u13) &
                                                       0x3Fu)));
                    emit3(&cur, 0x6CE0u,
                          (uint16_t)((uint16_t)r << 3),
                          (uint16_t)(s7 - 0x2F));
                next:
                    ++r;
                    ++rowtbl;
                }
            }
        }
    }
}

/* `st` WAS A PURE PASS-THROUGH HERE, forwarded to sis_sight and
 * touched by nothing in between, so it went with that routine's. */
void sis_gate(uint8_t *slot, int primary, const struct sis_sight *t)
{
    int16_t y;

    slot[0x1C] = 0;
    y = p_s16(slot + 0x20);
    if (-0x10 < y && y < 0x100) {
        slot[0x1C] = 1;
        sis_sight(slot, primary ? 0 : 1, NULL, t);
    }
}

/* 1EDA2 tilt lerp: signed two-word window lookup. Reads the table at
 * its own address - the base used to arrive with a `mem` beside it. */
static int16_t orient_tilt(uint32_t base, int32_t idx, int32_t frac)
{
    int16_t lo = at_s16((uint32_t)((int32_t)base + idx * 2));
    int16_t hi = at_s16((uint32_t)((int32_t)base + (idx + 1) * 2));
    int32_t d = (int32_t)hi - (int32_t)lo;

    return (int16_t)((int32_t)lo + ((frac * d) >> 6));
}

void sis_orient(struct sis_player_rec *slot)
{
    /* THE SIX CONTEXT FIELDS ARE GONE, and that is what makes this
     * routine's shim one `jmp`. They were a `mem` base, three table
     * addresses, an interpolation table pointer and the level word,
     * and rom3_1c014 BUILT ALL SIX INTO BSS AT EVERY CALL - five
     * stores plus a two-byte read widened through A1 - for a measured
     * 297 cycles of wrapper on a routine the ROM runs in 9,259. The
     * tables are map cells read through the at_ accessors now, and the
     * level word is read where the ROM reads it.
     *
     * THE SLOT IS THE PLAYER RECORD. The ROM passes one long and a
     * pointer IS that long on this target, so the parameter already
     * matched the ROM's signature as a bare uint8_t *; what it did not
     * carry was WHICH RECORD. The reach settles it - rose_x, rose_y
     * and rose_z, rose_sel, shape at +$CC and the four descriptors at
     * +$A4 all live past the marble record's +$7C end.
     *
     * THE BODY GOT FASTER TOO, by more than the wrapper explains: 6849
     * cycles to 6301 where the wrapper was only 297 of it. Reading a
     * table at an absolute address is movea.l #imm where reading it
     * through the context was a base plus a displacement, and this
     * routine does that in an eight-iteration loop and a four-triplet
     * one. 0.89x against the ROM to 0.85x.
     *
     * WHICH GATE WITNESSES WHICH HALF, measured by breaking each.
     * Pointing the orientation table at the sine table fails check-sub
     * on call 0, so the substitution holds the four addresses down.
     * READING THE LEVEL WORD ONE CELL OVER DOES NOT FAIL IT - attract
     * never sets $400394 to 4, which docs/reachability-census.md
     * records as gating thirteen dark routines - and is caught by this
     * routine's own F4-state4-fill fixture instead. */
    const int state = (int)at_s16(SIS_LEVEL_ADDR);
    const uint8_t *etable = SIS_AT(SIS_INTERPTAB_ADDR);

    uint16_t u1;
    uint16_t u6;
    uint16_t u2;
    uint16_t u3;
    uint32_t u14 = 0;
    int16_t s7 = 0;
    int16_t s8 = 0;
    int16_t s11 = 0;
    int i;
    int j;

    if (slot->cls == 0x0A) {
        u1 = 0;
        u6 = 0;
    } else {
        u1 = (uint16_t)((int32_t)rd_be32(slot->h.vel_x) >> 4);
        u6 = (uint16_t)((int32_t)rd_be32(slot->h.vel_y) >> 4);
    }
    u2 = (uint16_t)((int16_t)u1 < 0 ? -(int32_t)(int16_t)u1 : (int32_t)(int16_t)u1);
    u3 = (uint16_t)((int16_t)u6 < 0 ? -(int32_t)(int16_t)u6 : (int32_t)(int16_t)u6);
    if (u2 == 0 && u3 == 0 && state != 4)
        goto descs;
    if (u2 == 0 && u3 == 0) {
        u1 = 0x10;
        u6 = 0x10;
        u2 = 0x10;
        u3 = 0x10;
    }
    if (u2 == 0 || u3 == 0) {
        if (u2 == 0) {
            s7 = 0;
            s8 = 0x4000;
        } else {
            s7 = 0x4000;
            s8 = 0;
            u3 = u2;
        }
        u14 = u3;
        if ((int16_t)u1 >= 0)
            s7 = (int16_t)(-(int32_t)s7);
        if ((int16_t)u6 < 0)
            s8 = (int16_t)(-(int32_t)s8);
    } else {
        uint16_t e;
        uint32_t q;

        if (u3 < u2)
            e = (uint16_t)(((uint32_t)u3 << 14) / (uint32_t)u2);
        else
            e = (uint16_t)(((uint32_t)u2 << 14) / (uint32_t)u3);
        q = (uint32_t)e * (uint32_t)e;
        u14 = sis_table_lookup((uint16_t)(((q >> 14) + 0x4000u) & 0xFFFFu), etable);
        {
            uint16_t inv = (uint16_t)((0x10000000u / u14) & 0xFFFFu);

            if (u3 < u2) {
                s7 = (int16_t)(0x10000000u / u14);
                s8 = (int16_t)(((uint32_t)e * inv >> 14) & 0xFFFFu);
            } else {
                s8 = (int16_t)(0x10000000u / u14);
                s7 = (int16_t)(((uint32_t)e * inv >> 14) & 0xFFFFu);
            }
        }
        if ((int16_t)u1 >= 0)
            s7 = (int16_t)(-(int32_t)s7);
        if ((int16_t)u6 < 0)
            s8 = (int16_t)(-(int32_t)s8);
        if (u3 < u2)
            u14 = (u2 * u14 >> 14) & 0xFFFFu;
        else
            u14 = (u3 * u14 >> 14) & 0xFFFFu;
    }
    {
        uint16_t w = (uint16_t)(u14 / 7u);
        int16_t s9;
        int16_t s5;
        int16_t s12;
        int16_t local_12;
        int16_t local_14;
        int16_t local_16;
        int16_t local_18;
        int16_t local_1a;
        int16_t local_1c;
        int16_t s18;

        if (state == 4) {
            w = (uint16_t)(0x600u - w);
            if ((int16_t)w < 0)
                w = 0;
        }
        {
            int32_t w2 = 0x1922 - (int32_t)w;

            s18 = orient_tilt(SIS_SINETAB_ADDR, (int32_t)(int16_t)w >> 6,
                              (int32_t)(w & 0x3Fu));
            s11 = orient_tilt(SIS_SINETAB_ADDR, (int32_t)(int16_t)w2 >> 6,
                              w2 & 0x3F);
        }
        s9 = (int16_t)((int32_t)s8 * (int32_t)s8 >> 14);
        s5 = (int16_t)((int32_t)s7 * (int32_t)s7 >> 14);
        s12 = (int16_t)((int32_t)s7 * (int32_t)(int16_t)((int32_t)s8 * (int32_t)(0x4000 - s18) >> 14) >> 14);
        local_12 = (int16_t)(-((int32_t)s11 * (int32_t)s7) >> 14);
        local_1c = s12;
        local_14 = (int16_t)((int32_t)s11 * (int32_t)s8 >> 14);
        local_1a = (int16_t)(-(int32_t)local_12);
        local_18 = (int16_t)(-(int32_t)local_14);
        local_16 = s18;
        for (i = 0; i < 2; i++) {
            int16_t v0 = (int16_t)rd_be16(slot->rose_x + (size_t)i * 2u);
            int16_t v1 = (int16_t)rd_be16(slot->rose_y + (size_t)i * 2u);
            int16_t v2 = (int16_t)rd_be16(slot->rose_z + (size_t)i * 2u);
            int16_t n0 = (int16_t)(((int32_t)(int16_t)(s9 + (int16_t)((int32_t)s18 * (int32_t)s5 >> 14)) * (int32_t)v0 +
                                    (int32_t)s12 * (int32_t)v1 + (int32_t)local_12 * (int32_t)v2) >> 14);
            int16_t n1 = (int16_t)(((int32_t)local_1c * (int32_t)v0 +
                                    (int32_t)(int16_t)(s5 + (int16_t)((int32_t)s18 * (int32_t)s9 >> 14)) * (int32_t)v1 +
                                    (int32_t)local_14 * (int32_t)v2) >> 14);
            int16_t n2 = (int16_t)(((int32_t)local_1a * (int32_t)v0 + (int32_t)local_18 * (int32_t)v1 +
                                    (int32_t)local_16 * (int32_t)v2) >> 14);

            if (slot->rose_sel == (uint8_t)i) {
                uint32_t len = (uint32_t)((int32_t)n0 * (int32_t)n0 +
                                          (int32_t)n1 * (int32_t)n1 + (int32_t)n2 * (int32_t)n2);

                if (len < 0x1F80000u || len > 0x2080000u) {
                    uint16_t g = sis_table_lookup((uint16_t)((0x2000000u / ((len >> 14) & 0xFFFFu)) & 0xFFFFu),
                                                  etable);
                    n0 = (int16_t)((int32_t)(int16_t)g * (int32_t)n0 >> 14);
                    n1 = (int16_t)((int32_t)(int16_t)g * (int32_t)n1 >> 14);
                    n2 = (int16_t)((int32_t)(int16_t)g * (int32_t)n2 >> 14);
                }
            }
            wr_be16(slot->rose_x + (size_t)i * 2u, (uint16_t)n0);
            wr_be16(slot->rose_y + (size_t)i * 2u, (uint16_t)n1);
            wr_be16(slot->rose_z + (size_t)i * 2u, (uint16_t)n2);
        }
        /* THE ROM WALKS THESE AS ONE BLOCK, advancing `b` by 16 from
         * $74 through $84 to $94, and the three arrays really are
         * contiguous - the assertions below their declarations say so.
         * SELECTING THE ARRAY RATHER THAN STRIDING OUT OF rose_x is
         * clang-tidy's doing and it is right: a stride that leaves a
         * declared field is out of bounds whatever the layout happens
         * to be. MEASURED COST: 32 cycles on 6333, 0.85x to 0.86x. */
        for (i = 0; i < 3; i++) {
            uint8_t *b = i == 0 ? slot->rose_x
                                : (i == 1 ? slot->rose_y : slot->rose_z);
            int16_t a = (int16_t)rd_be16(b);
            int16_t c = (int16_t)rd_be16(b + 2);

            wr_be16(b + 4, (uint16_t)(-(int32_t)a));
            wr_be16(b + 6, (uint16_t)(-(int32_t)c));
            wr_be16(b + 8, (uint16_t)((int32_t)a + (int32_t)c));
            wr_be16(b + 10, (uint16_t)(-(int32_t)c - (int32_t)a));
            wr_be16(b + 12, (uint16_t)((int32_t)a - (int32_t)c));
            wr_be16(b + 14, (uint16_t)((int32_t)c - (int32_t)a));
        }
        slot->rose_sel = (uint8_t)(slot->rose_sel + 1u);
        if (slot->rose_sel == 8)
            slot->rose_sel = 0;
    }
descs:
    {
        uint32_t dd[8];
        int16_t local_1e = (int16_t)rd_be16(slot->scr_x);
        int16_t s7b = (int16_t)rd_be16(slot->scr_y);
        int c10 = 0;

        if (slot->h.mode == 0x08) {
            uint32_t p = rd_be32(slot->shape);
            /* The slot's +$CC holds an ABSOLUTE address and this reads
             * the long there as two words, the way the ROM does. */
            uint32_t v = ((uint32_t)at_u16(p) << 16) | (uint32_t)at_u16(p + 2u);

            if (v == 0x215C6u)
                c10 = 1;
            else if (v == 0x215EAu)
                c10 = 2;
        }
        for (j = 0; j < 8; j++) {
            int16_t a = (int16_t)rd_be16(slot->rose_x + (size_t)j * 2u);
            int16_t b = (int16_t)rd_be16(slot->rose_y + (size_t)j * 2u);
            int16_t c = (int16_t)rd_be16(slot->rose_z + (size_t)j * 2u);
            int16_t hi;
            int16_t lo;

            if (c10 == 1)
                c = (int16_t)((int32_t)c - ((int32_t)c >> 2));
            else if (c10 == 2)
                c = (int16_t)(((int32_t)c >> 1) + (int32_t)c);
            hi = (int16_t)(((((int32_t)b - (int32_t)a) >> 10) + (int32_t)local_1e * 2) >> 1);
            lo = (int16_t)(((((int32_t)c - (((int32_t)a + (int32_t)b) >> 1)) >> 10) +
                            (int32_t)(s7b + 7) * 2) >> 1);
            dd[j] = ((uint32_t)(uint16_t)hi << 16) | (uint16_t)lo;
        }
        for (j = 0; j < 7; j++) {
            for (i = j + 1; i < 8; i++)
                if ((int16_t)(dd[i] >> 16) < (int16_t)(dd[j] >> 16)) {
                    uint32_t t2 = dd[j];

                    dd[j] = dd[i];
                    dd[i] = t2;
                }
        }
        for (j = 0; j < 4; j++) {
            int16_t s8b = (int16_t)(dd[(ptrdiff_t)(2 * j)] >> 16);
            int16_t s11b = (int16_t)(dd[(ptrdiff_t)(2 * j)] & 0xFFFFu);
            int16_t s9 = (int16_t)((int16_t)(dd[2 * j + 1] >> 16) - s8b);
            int16_t s12 = (int16_t)((int16_t)(dd[2 * j + 1] & 0xFFFFu) - s11b);
            int16_t s5;
            int16_t s18;

            if (s9 > 2)
                s9 = 2;
            s5 = (int16_t)(s12 < 0 ? -(int32_t)s12 : (int32_t)s12);
            if (s5 > 0x0C)
                s5 = 0x0C;
            s18 = at_s16((uint32_t)((int32_t)SIS_ORITAB_ADDR +
                                    (s9 + s5 * 3) * 2));
            if (s12 < 0) {
                s18 = (int16_t)((int32_t)s18 - 0x8000);
                s8b = (int16_t)(s9 - 6 + s8b);
                s11b = (int16_t)(s12 + s11b);
            }
            wr_be16(slot->desc[j], (uint16_t)s18);
            wr_be16(slot->desc[j] + 2, (uint16_t)s8b);
            wr_be16(slot->desc[j] + 4,
                    (uint16_t)((int32_t)s11b +
                               (int32_t)(int8_t)at_b(
                                   (uint32_t)((int32_t)SIS_ORIBIAS_ADDR +
                                              s5))));
        }
    }
}
