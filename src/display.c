/* Sprite emitter: two script formats share one row loop each.
 * The 0xFF form packs the stepped pack from byte 3 plus the
 * sprite x byte and dx, holding y from byte 2 plus the sprite y
 * byte and dy; the plain form steps the other pack from bytes 1
 * and 4 plus the base. Both append one triplet per row plus the
 * running index word and bump the entry count.
 */
#include "display.h"
#include "olist.h"

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void append(struct sis_emit *e, uint16_t fa, uint16_t fe,
                   uint16_t f6)
{
    *e->fa++ = fa;
    *e->fe++ = fe;
    *e->f6++ = f6;
    *e->ib++ = (int16_t)*e->count;
    *e->count = (uint16_t)(*e->count + 1u);
}

void sis_emit_sprite(const uint8_t *mem, uint32_t spr, int16_t dx,
                     int16_t dy, uint16_t flags, struct sis_emit *e)
{
    uint32_t scr;
    const uint8_t *sc;
    int flip;
    uint16_t fbits;
    int step;
    int8_t count;
    int8_t sx;
    int8_t sy;

    if (spr == SIS_EMIT_SKIP) {
        return;
    }
    scr = rd_be32(mem + spr + 8);
    flip = (int)(scr & 1u);
    sc = mem + (scr & 0xFFFFFFFEu);
    sx = (int8_t)mem[spr];
    sy = (int8_t)mem[spr + 1];
    if (flip == 0) {
        fbits = 0;
        step = 0x100;
    } else {
        fbits = 0x8000;
        step = -0x100;
    }
    if (sc[0] == 0xFF) {
        /* Counted form: stepped pack from byte 3, y part fixed. */
        uint16_t ypart = (uint16_t)(((int)sy + (int)dy + (int)(int8_t)sc[5]) * 0x20 & 0x3FE0);
        uint16_t xhi = (uint16_t)(fbits & 0xFF00u);
        uint16_t xpack;

        count = (int8_t)sc[2];
        xpack = (uint16_t)(((int)(int8_t)sc[3] + (int)sx + (int)dx) * 0x20 & 0x3FE0);
        for (;;) {
            uint16_t f6 = (uint16_t)((uint16_t)(xhi | sc[4]) | ypart);

            append(e, (uint16_t)(flags | rd_be16(sc + 6)), xpack, f6);
            xhi = (uint16_t)(f6 & 0xFF00u);
            xpack = (uint16_t)(xpack + step);
            sc += 4;
            count = (int8_t)(count - 1);
            if (count == 0) {
                break;
            }
        }
    } else {
        /* Plain form: stepped y pack, fixed x pack. */
        int8_t cx = (int8_t)sc[2];
        int8_t cy = (int8_t)sc[3];
        const uint8_t *pw = sc + 4;
        uint16_t pack = (uint16_t)(((int)(int8_t)sc[1] + (int)sx + (int)dx) * 0x20 & 0x3FE0);
        uint16_t f6hi = (uint16_t)((uint16_t)cx | (uint16_t)(fbits & 0xFF00u));

        count = (int8_t)sc[0];
        for (;;) {
            uint16_t f6 = (uint16_t)(f6hi | (uint16_t)(((int)cy + (int)sy + (int)dy) * 0x20 & 0x3FE0));

            append(e, (uint16_t)(flags | rd_be16(pw)), pack, f6);
            pw += 2;
            pack = (uint16_t)(pack + step);
            count = (int8_t)(count - 1);
            if (count == 0) {
                break;
            }
        }
    }
}

/* Display-list builder: one frame of triplets plus the running
 * index and the entry count. Masks are the ROM packing: 0x3FE0
 * keeps bits 5..13, 0x1FF keeps the low 9, 0x7FF the low 11.
 * Shifts on signed shorts round toward negative infinity on the
 * 68010; the host builds with gcc, which matches. The tile,
 * HUD, and marble tables live in the same image at the offsets
 * the tables struct names. */

#define SIS_MASK 0x3FE0u

/* Scale a sign-extended index into a table offset.
 *
 * The ROM reads the index byte with move.b then ext.w and ext.l
 * and scales it as a LONG - $27A16's asl.l #2 for the pointer
 * tables, $27E84's asl.l #4 for $401650, and $27114's asl.l #2
 * plus adds for the twelve-byte stride - so a negative index
 * lands BELOW the table and the sum wraps in the 68010's 32
 * bits.
 *
 * The wrap has to happen in a uint32_t, not in the pointer
 * arithmetic: on a 64-bit host "mem + tab + (size_t)(idx * 4)"
 * for a negative index walks four gigabytes forward instead of
 * a few hundred bytes back. */
static uint32_t b_off(uint32_t tab, int32_t idx, uint32_t scale)
{
    return (uint32_t)(tab + (uint32_t)idx * scale);
}

static uint32_t b_rec(const struct sis_btables *t, uint32_t tab,
                      int32_t idx)
{
    return rd_be32(t->mem + b_off(tab, idx, 4u));
}

static int16_t b_s16(const struct sis_btables *t, uint32_t rec,
                     uint32_t off)
{
    return (int16_t)rd_be16(t->mem + rec + off);
}

static void counted(struct sis_emit *e, int *status)
{
    *status = 0x4000 | *e->count;
}

static void triple_loop(struct sis_emit *e, int *status,
                        const uint8_t *p, unsigned cap, uint16_t pen,
                        int plain)
{
    unsigned n;

    for (n = 0; rd_be16(p) != 0 && n < cap; ++n, p += 6) {
        uint16_t raw = rd_be16(p);
        uint16_t fa = raw & 0x7FFu;
        uint16_t fe = (uint16_t)(((uint32_t)(rd_be16(p + 2) + 0x18) *
                                          0x20u) &
                                 SIS_MASK);

        if (plain || (raw & 0x4000u) != 0) {
            fe |= 0x8000u;
        } else {
            fa |= pen;
        }
        append(e, fa, fe,
               (uint16_t)(((raw >> 11) & 7u) | (raw & 0x8000u) |
                           (((uint32_t)(rd_be16(p + 4) + 0x10) *
                             0x20u) &
                            SIS_MASK)));
        counted(e, status);
    }
}

int sis_build(const struct sis_btables *t, uint8_t *list,
              unsigned opt_ae, int nosort,
              const struct sis_ext_tables *xt, struct sis_bpage *pg,
              uint16_t *count)
{
    uint8_t *mem = t->mem;
    struct sis_bpage *p = &pg[(((opt_ae ^ 8u) & 8u) != 0)];
    struct sis_emit e;
    unsigned n = 0;
    unsigned i;
    int status = 0x3C;

    /* Two exits, matching the ROM's: the -1 terminator at
     * $26F64 and the queue-pointer bound at $26F6E, which is
     * $4003DB against a $4003BC base - the 31 bytes
     * SIS_OLIST_NSLOTS names. There is NO id range check in the
     * ROM, so there is none here: an id past the table's 31
     * entries indexes $1F0E2 anyway and reads whatever long
     * follows it. */
    while (n < SIS_OLIST_NSLOTS && list[n] != SIS_OLIST_END) {
        /* Records are even-aligned in work RAM (an odd address
         * would fault the 68010), so this cast stays aligned. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
        sis_extents((struct sis_extent_head *)
                        (mem + b_rec(t, t->idmap, (int8_t)list[n])), // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                    xt);
#pragma GCC diagnostic pop
        ++n;
    }
    if (!nosort) {
        const int16_t *vv[SIS_BUILD_IDS];

        for (i = 0; i < SIS_BUILD_IDS; ++i) {
            /* Same even-alignment invariant as above. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
            /* A plain 0-to-31 loop counter, so the cast is a
             * widening, not the ROM's sign-extended record
             * index. */
            vv[i] = (const int16_t *)(mem +
                                      b_rec(t, t->idmap, (int32_t)i) + 2);
#pragma GCC diagnostic pop
        }
        sis_sort_by(list, 1, vv, SIS_BUILD_IDS);
        sis_sort_by(list, 2, vv, SIS_BUILD_IDS);
        sis_sort_by(list, 3, vv, SIS_BUILD_IDS);
    }
    /* $26FD0: publish the flipped option word. $26F3E reads
     * $4003AE, XORs bit 3 and stores the result to $4003B0,
     * which $287B6 then forwards to the $860000 video register.
     * Dropping this write renders into the right buffer but
     * never tells the hardware to show it. The ROM does it here,
     * after the sort passes and before the index fill, and
     * re-reads the cell for its own page select rather than
     * keeping the value in a register. */
    mem[t->b0] = (uint8_t)((opt_ae ^ 8u) >> 8);
    mem[t->b0 + 1u] = (uint8_t)(opt_ae ^ 8u);
    for (i = 0; i < SIS_BUILD_INDEX_WORDS; ++i) {
        p->ix[i] = (int16_t)i;
    }
    e.fa = p->fa;
    e.fe = p->fe;
    e.f6 = p->f6;
    e.ib = p->ib;
    e.count = count;
    *count = 0;
    n = 0;
    for (;;) {
        uint8_t id;
        uint32_t r;
        unsigned type;
        int32_t idx;

        if (n > SIS_OLIST_NSLOTS - 1) {
            break;
        }
        id = list[n];
        /* The terminator only. $2705E's loop head tests exactly
         * three things - the -1 byte, the queue-pointer bound
         * and the 60-entry cap - and an id range check is not
         * one of them. The port used to break here for an id of
         * 32 or more, which did not merely skip that entry: it
         * ABANDONED every later entry in the queue, where
         * $28216 advances the pointer and carries on. */
        if (id == SIS_OLIST_END) {
            break;
        }
        status = 0x3C;
        if (*count > SIS_BUILD_MAX - 1) {
            break;
        }
        /* $27084 reads the queue byte with move.b then ext.w
         * and ext.l, like every other index in this routine. */
        r = b_rec(t, t->idmap, (int8_t)id); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
        type = mem[r];
        /* Signed: every use of this byte in the ROM goes
         * through ext.w and ext.l first. */
        idx = (int8_t)mem[r + 1]; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
        if (type > 0 && type < 0x10) {
            uint32_t rr;

            switch (type) {
            case 1: {
                int c;
                int16_t y14;
                int y15;
                int16_t x3;
                int y17;
                uint16_t pen;
                int local = 0;

                rr = b_rec(t, t->eff6, idx);
                if (mem[rr + 0x1C] == 0) {
                    break;
                }
                /* These five come from the ARM record rr, not the
                 * queue record r. $2726C, $27280, $27298, $27318 and
                 * $2733E each reload A5 from D3, and $2725C set D3 to
                 * $1EFF6[idx]. A1 - the queue record - is read exactly
                 * once in this arm, at $2724C for the index, and never
                 * again. $27278 sign-extends the $1A byte; every use
                 * of it is an equality against a value under $80, so
                 * the sign is not observable here, but it is what the
                 * ROM reads. */
                c = (int8_t)mem[rr + 0x1A]; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                y14 = b_s16(t, rr, 0x1E);
                y15 = y14 + 0x18;
                x3 = b_s16(t, rr, 0x20);
                y17 = x3 + 0x10;
                pen = (uint16_t)((int8_t)mem[rr + 0x19] << 11);
                if (c != 4 && c != 0x0A && c != 0x0B && c != 9 &&
                    c != 2 && c != 1 && c != 5) {
                    unsigned u2 = 5;
                    int y11 = y17;
                    int y20 = y15;

                    if (c == 8) {
                        uint32_t slot = rd_be32(mem + rr + 0xCC);
                        uint32_t pointed = rd_be32(mem + slot);

                        if (pointed == 0x215C6u) {
                            u2 = 0x104;
                            local = 1;
                            y11 = x3 + 0x0B;
                        } else if (pointed == 0x215EAu) {
                            u2 = 0x108;
                            y20 = y14 + 0x1A;
                            local = 2;
                        }
                    }
                    append(&e, (uint16_t)(pen | u2),
                           (uint16_t)(((uint32_t)(y20 - 8) * 0x20u) &
                                      SIS_MASK),
                           (uint16_t)(((y11 & 0x1FF) << 5) | 1));
                    if (c == 8 && local != 0) {
                        u2 = ((unsigned)pen | u2) + 2u;
                    } else {
                        u2 = (unsigned)pen | 3u;
                    }
                    append(&e, (uint16_t)u2,
                           (uint16_t)(((y20 & 0x1FF) << 5)),
                           (uint16_t)(((y11 & 0x1FF) << 5) | 1));
                }
                if (c != 2 && c != 9 && c != 1 && c != 5) {
                    const uint8_t *q = mem + rr + 0xA4;
                    unsigned k;

                    for (k = 0; rd_be16(q) != 0 && k < 4;
                         ++k, q += 6) {
                        uint16_t w0 = rd_be16(q);

                        append(&e, (uint16_t)(pen | (w0 & 0x7FFu)),
                               (uint16_t)(((uint32_t)(rd_be16(q + 2) +
                                                      0x18) *
                                           0x20u) & SIS_MASK),
                               (uint16_t)(((w0 >> 11) & 7u) |
                                           (pen & 0x8000u) |
                                           (((uint32_t)(rd_be16(q + 4) +
                                                        0x10) *
                                             0x20u) & SIS_MASK)));
                        counted(&e, &status);
                    }
                }
                if (c != 4 && c != 0x0A && c != 0x0B && c != 9 &&
                    c != 2 && c != 1 && c != 5 &&
                    (c != 8 || local == 0)) {
                    append(&e, (uint16_t)(pen | 7u),
                           (uint16_t)(((uint32_t)(y14 + 0x10) * 0x20u) &
                                      SIS_MASK),
                           (uint16_t)(((pen >> 15) & 1u) |
                                       (((uint32_t)(x3 + 0x15) * 0x20u) &
                                        SIS_MASK)));
                }
                if (c == 2 || c == 9 || c == 1 || c == 5) {
                    /* rr+$5A and two loads: $27614 then $27618. Three of
                     * this arm's four emits are two loads deep; the rr+$D4
                     * one below is not, which is what proves the reading. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x5A)),
                                    (int16_t)y15, (int16_t)y17, pen,
                                    &e);
                }
                triple_loop(&e, &status, mem + rr + 0x38, 5, pen, 0);
                if (mem[rr + 0x67] != 0) {
                    /* rr+$62 and two loads: $27704 then $27708. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x62)),
                                    (int16_t)y15, (int16_t)y17, 0x1000,
                                    &e);
                }
                if (mem[rr + 0xD1] != 0) {
                    /* rr+$CC and two loads: $2772C then $27730. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0xCC)),
                                    (int16_t)y15, (int16_t)y17, 0x1000,
                                    &e);
                }
                if (mem[rr + 0xD8] != 0 && c != 4 && c != 0x0A &&
                    c != 0x0B && c != 7 && c != 2) {
                    int yy = y17;

                    if (c == 6) {
                        yy = x3 + 0x20;
                    }
                    /* rr+$D4 with ONE load. $277A8 is a bare
                     * "move.l $D4(A5),-(A7)" with no movea.l ahead of it,
                     * unlike the three above - not a missing load. */
                    sis_emit_sprite(mem, rd_be32(mem + rr + 0xD4),
                                    (int16_t)(y15 + (int8_t)mem[rr + 0x68]),
                                    (int16_t)(yy + 0x10), pen, &e);
                }
                break;
            }
            case 2: {
                int y;
                int x;
                uint32_t spr;

                rr = b_rec(t, t->effe, idx);
                status = -64;
                if (mem[rr + 0x1C] == 0) {
                    break;
                }
                y = b_s16(t, rr, 0x1E) + 0x18;
                x = b_s16(t, rr, 0x20) + 0x10;
                /* NO coordinate window. Every sibling arm culls on
                 * y with a "moveq #-$40,D0 / cmp.w / bge" pair, but
                 * this one has no comparison on either coordinate:
                 * $277EC falls straight through to the $277F2
                 * dispatch, and the arm's only two exits are the
                 * byte gates at $277D2 and $278E0. The port used to
                 * cull on -$40..$100 here, dropping sprites the ROM
                 * emits. */
                /* $27832's sprite is rr+$5A two loads deep ($2782C
                 * then $27830). $27812's is the bare ROM address
                 * $21F36, pushed by "pea" at $2780A. */
                spr = mem[rr + 0x18] == 2
                    ? rd_be32(mem + rd_be32(mem + rr + 0x5A))
                    : 0x21F36u;
                sis_emit_sprite(mem, spr, (int16_t)y, (int16_t)x, 0x2800,
                                &e);
                triple_loop(&e, &status, mem + rr + 0x38, 5, 0, 1);
                if (mem[rr + 0x67] != 0) {
                    /* rr+$62 and two loads: $278F6 then $278FA. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x62)),
                                    (int16_t)y, (int16_t)x, 0x1000, &e);
                }
                break;
            }
            case 3:
            case 5:
            case 0x0A:
            case 0x0C: {
                int y;

                rr = b_rec(t, t->f016, idx);
                status = type == 3 ? -64 : type == 5 ? -64 : -32;
                if (type == 3) {
                    int x;
                    y = b_s16(t, rr, 0x4E) + 0x18;
                    x = b_s16(t, rr, 0x50) + 0x10;
                    /* b_s16 spans the full int16 range, so this
                     * lower bound is live; cppcheck's unsigned
                     * rd_be16 model says otherwise. */
                    // cppcheck-suppress knownConditionTrueFalse
                    if (x > -0x40 && x < 0x160) {
                        /* All four sprites are reached through
                         * TWO loads, the same shape type $29
                         * uses: $27A64 is
                         * "movea.l $0040044A.l,A0" and $27A6A is
                         * "move.l (A0),-(A7)", and $27AB4 and
                         * $27AB8 do the same from rr+$42.
                         *
                         * The fourth one is at rr+$42, NOT
                         * rr+$108: b_rec scales its index by
                         * four, which is right where its third
                         * argument is a table index and wrong
                         * here, where $42 is a byte offset.
                         * Measured on the board - a chain staged
                         * at rr+$42 is the one that fires, and a
                         * different chain at rr+$108 is
                         * ignored. */
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + t->r444a)),
                                        (int16_t)y, (int16_t)x, 0x3800,
                                        &e);
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + t->r444e)),
                                        (int16_t)y, (int16_t)x, 0x3800,
                                        &e);
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + t->r4452)),
                                        (int16_t)y, (int16_t)x, 0x3800,
                                        &e);
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + rr + 0x42u)),
                                        (int16_t)y, (int16_t)x, 0x3000,
                                        &e);
                    }
                } else if (type == 5) {
                    y = b_s16(t, rr, 0x50) + 0x10;
                    /* b_s16 spans the full int16 range, so this
                     * lower bound is live; cppcheck's unsigned
                     * rd_be16 model says otherwise. */
                    // cppcheck-suppress knownConditionTrueFalse
                    if (y > -0x40 && y < 0x100) {
                        /* rr+$42 and two loads, as type 3:
                         * $27E16 then $27E1A. */
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + rr + 0x42u)),
                                        (int16_t)(b_s16(t, rr, 0x4E) +
                                                  0x17),
                                        (int16_t)y, 0x1800, &e);
                    }
                } else if (type == 0x0A) {
                    y = b_s16(t, rr, 0x50) + 0x10;
                    /* b_s16 spans the full int16 range, so this
                     * lower bound is live; cppcheck's unsigned
                     * rd_be16 model says otherwise. */
                    // cppcheck-suppress knownConditionTrueFalse
                    if (y > -0x40 && y < 0x120) {
                        /* rr+$42 and two loads: $27E6C then
                         * $27E70. */
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + rr + 0x42u)),
                                        (int16_t)(b_s16(t, rr, 0x4E) +
                                                  0x18),
                                        (int16_t)y, 0x3000, &e);
                    }
                } else {
                    y = b_s16(t, rr, 0x50) + 0x10;
                    /* b_s16 spans the full int16 range, so this
                     * lower bound is live; cppcheck's unsigned
                     * rd_be16 model says otherwise. */
                    // cppcheck-suppress knownConditionTrueFalse
                    /* MINUS $20, not minus $40. $27DA0 is
                     * "moveq #-$20,D0" where the sibling arms
                     * use -$40, so this window's lower edge is
                     * $20 higher than theirs. */
                    if (y > -0x20 && y < 0x100) {
                        /* rr+$42 and two loads: $27DC0 then
                         * $27DC4. */
                        sis_emit_sprite(mem,
                                        rd_be32(mem +
                                                rd_be32(mem + rr + 0x42u)),
                                        (int16_t)(b_s16(t, rr, 0x4E) +
                                                  0x18),
                                        (int16_t)y, 0x3800, &e);
                    }
                }
                break;
            }
            case 4: {
                int y;

                rr = b_rec(t, t->f006, idx);
                status = -32;
                y = b_s16(t, rr, 0x2A) + 0x10;
                /* b_s16 spans the full int16 range, so this lower
                 * bound is live; cppcheck's unsigned rd_be16
                 * model says otherwise. */
                // cppcheck-suppress knownConditionTrueFalse
                if (y > -0x20 && y < 0x100) {
                    /* rr+$58 and two loads: $27B14 then $27B18. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x58)),
                                    (int16_t)(b_s16(t, rr, 0x28) +
                                              0x18),
                                    (int16_t)y, 0x2000, &e);
                    triple_loop(&e, &status, mem + rr + 0x2C, 5, 0,
                                1);
                }
                break;
            }
            case 6: {
                int x14;
                int y3;
                int y4;
                int32_t diff;
                int s9;

                rr = b_rec(t, t->f016, idx);
                status = -64;
                x14 = b_s16(t, rr, 0x4E);
                y3 = b_s16(t, rr, 0x50);
                y4 = y3 + 0x10;
                diff = (int32_t)rd_be32(mem + rr + 0x42) -
                    (int32_t)rd_be32(mem + rr + 0x46);
                s9 = (int16_t)(diff >> 2);
                /* y3 spans the full int16 range from b_s16, so this
                 * lower bound is live; cppcheck's unsigned
                 * rd_be16 model says otherwise. */
                // cppcheck-suppress knownConditionTrueFalse
                if (y4 > -0x40 && y4 < 0x140) {
                    uint32_t spr = rd_be32(mem + rr + 0x42);
                    uint16_t fl = rd_be32(mem + spr) < 0x220EEu
                        ? 0x2800u : 0x3800u;

                    /* The sprite is rr+$42 two loads deep ($27F54 then
                     * $27F58) - the same value this arm already reads for
                     * its flag test, since $27F30 compares "(A5)"
                     * against $220EE. */
                    sis_emit_sprite(mem, rd_be32(mem + spr),
                                    (int16_t)(x14 + 0x18),
                                    (int16_t)y4, fl, &e);
                    if ((int32_t)rd_be32(mem + rr + 0x46) ==
                        0x2227Au) {
                        uint16_t u = rd_be16(mem + 0x20F64u +
                                             (size_t)((uint32_t)s9 * 2u));

                        if (u != 0xFFFFu) {
                            int yy = x14 + 0x20;
                            int xx = (int8_t)mem[0x20F92u +
                                                  (uint32_t)s9] +
                                y3 - 0x30;
                            int k;

                            for (k = 0; k < 4; ++k) {
                                append(&e, (uint16_t)(u & 0x7FFu),
                                       (uint16_t)(((uint32_t)(yy & 0x1FF) <<
                                                  5u) |
                                                  0x8000u),
                                       (uint16_t)(((u >> 11) & 7u) |
                                                  ((uint32_t)(xx & 0x1FF) <<
                                                   5u)));
                                counted(&e, &status);
                                yy += 8;
                                xx += 4;
                            }
                        }
                    }
                }
                break;
            }
            case 7:
            case 8:
            case 9: {
                int y;

                rr = rd_be32(mem + b_off(t->f096, idx, 4u));
                status = -16;
                y = b_s16(t, rr, 0x22) + 0x10;
                /* b_s16 spans the full int16 range, so this lower
                 * bound is live; cppcheck's unsigned rd_be16
                 * model says otherwise. */
                // cppcheck-suppress knownConditionTrueFalse
                if (y > -0x10 && y < 0x100) {
                    uint16_t fl = type == 7 ? 0x2800u
                        : type == 8 ? 0x3000u : 0x2000u;

                    /* rr+$1C and two loads. The ROM has three separate
                     * arms here ($28018, $2806E, $280C4) differing only in
                     * constants; their emits are $2805E/$28062,
                     * $280B4/$280B8 and $2810A/$2810E. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x1C)),
                                    (int16_t)(b_s16(t, rr, 0x20) + 0x18),
                                    (int16_t)y, fl, &e);
                }
                break;
            }
            case 0x0E: {
                int y;

                rr = rd_be32(mem + b_off(t->f07a, idx, 4u));
                status = -48;
                y = b_s16(t, rr, 0x2A) + 0x10;
                /* b_s16 spans the full int16 range, so this lower
                 * bound is live; cppcheck's unsigned rd_be16
                 * model says otherwise. */
                // cppcheck-suppress knownConditionTrueFalse
                if (y > -0x30 && y < 0x120) {
                    /* rr+$3A and two loads: $27C06 then $27C0A. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x3A)),
                                    (int16_t)(b_s16(t, rr, 0x28) + 0x18),
                                    (int16_t)y, 0x3000, &e);
                }
                break;
            }
            case 0x0F: {
                int y;

                rr = rd_be32(mem + b_off(t->f0ba, idx, 4u));
                status = -16;
                y = b_s16(t, rr, 0x22) + 0x10;
                /* b_s16 spans the full int16 range, so this lower
                 * bound is live; cppcheck's unsigned rd_be16
                 * model says otherwise. */
                // cppcheck-suppress knownConditionTrueFalse
                if (y > -0x10 && y < 0x100) {
                    /* rr+$1C and two loads: $2816A then $2816E. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x1C)),
                                    (int16_t)(b_s16(t, rr, 0x20) + 0x18),
                                    (int16_t)y, 0x3800, &e);
                    triple_loop(&e, &status, mem + rr + 0x26, 3,
                                0, 1);
                }
                break;
            }
            default: {
                int x14;
                int y3;
                int y4;

                rr = b_rec(t, t->f016, idx);
                status = -32;
                x14 = b_s16(t, rr, 0x4E);
                y3 = b_s16(t, rr, 0x50);
                y4 = y3 + 0x10;
                /* y3 spans the full int16 range from b_s16, so this
                 * lower bound is live; cppcheck's unsigned
                 * rd_be16 model says otherwise. */
                // cppcheck-suppress knownConditionTrueFalse
                if (y4 > -0x20 && y4 < 0x100) {
                    int y15 = y3 - 0x30;
                    int od = mem[rr + 0x1F] == 0x0D;

                    /* rr+$42 and two loads: $27C66 then $27C6A. $0B and
                     * $0D share this arm - the jump table at $270D6 sends
                     * both to $27C16. */
                    sis_emit_sprite(mem,
                                    rd_be32(mem +
                                            rd_be32(mem + rr + 0x42)),
                                    (int16_t)(x14 + 0x18), (int16_t)y4,
                                    0x1800, &e);
                    if (od) {
                        y15 = y3 - 0x2C;
                    }
                    append(&e, 0x500u,
                           (uint16_t)(((uint32_t)(x14 + 0x10) * 0x20u &
                                       SIS_MASK) |
                                       0x8000u),
                           (uint16_t)(((uint32_t)(y15 & 0x1FF) << 5u) |
                                       6u | (od ? 0x8000u : 0u)));
                    counted(&e, &status);
                    y15 += od ? -4 : 4;
                    append(&e, 0x500u,
                           (uint16_t)(((uint32_t)(x14 + 0x18) * 0x20u &
                                       SIS_MASK) |
                                       0x8000u),
                           (uint16_t)(((uint32_t)(y15 & 0x1FF) << 5u) |
                                       6u | (od ? 0x8000u : 0u)));
                    counted(&e, &status);
                }
                break;
            }
            }
        } else if (type == 0x29) {
            uint32_t row = b_off(t->t1658, idx, 0x10u);
            int y = (int16_t)rd_be16(mem + row + 6) + 0x10;

            status = -64;
            if (y > -0x40 && y < 0x100) {
                /* TWO loads, not one. $27EC4 is
                 * "movea.l $8(A1),A0" and $27EC8 is
                 * "move.l (A0),-(A7)", so the sprite argument is
                 * the long AT the long this cell holds. Measured
                 * on the board: $26F3E's output is byte-identical
                 * to calling $1A8D2 with the doubly-dereferenced
                 * address and nothing like the singly-
                 * dereferenced one. */
                sis_emit_sprite(mem, rd_be32(mem + rd_be32(mem + row)),
                                (int16_t)((int16_t)rd_be16(mem + row + 4) +
                                          0x18),
                                (int16_t)y, 0x2000, &e);
            }
        } else if (type == 0x2A) {
            uint32_t h = b_off(t->t098c, idx, 12u);
            int y = (int16_t)rd_be16(mem + h + 8) + 0x10;

            status = -64;
            if (y > -0x40 && y < 0x100) {
                uint16_t u15;
                int y17;
                int y14 = (int16_t)rd_be16(mem + h + 8) + 0x0B;

                if (mem[b_off(t->t0996, idx, 12u)] == 0) {
                    u15 = 0x100u;
                    y17 = (int16_t)rd_be16(mem + h + 6) + 0x0C;
                } else {
                    u15 = 0x102u;
                    y17 = (int16_t)rd_be16(mem + h + 6) + 0x17;
                }
                u15 |= (uint16_t)((uint32_t)idx << 11);
                append(&e, u15, (uint16_t)((y17 & 0x1FF) << 5),
                       (uint16_t)(((uint32_t)y14 * 0x20u) & SIS_MASK));
                counted(&e, &status);
                append(&e, (uint16_t)(u15 + 1u),
                       (uint16_t)(((uint32_t)(y17 + 8) * 0x20u) &
                                  SIS_MASK),
                       (uint16_t)(((uint32_t)y14 * 0x20u) & SIS_MASK));
                counted(&e, &status);
            }
        } else if (type == 0x2C) {
            /* $2790E is mulu.w, a SIXTEEN-bit unsigned
             * multiply on the sign-extended value, so this one
             * truncates to a word before scaling where the
             * asl.l arms above do not. The two widths are
             * genuinely different and b_off cannot serve both. */
            uint32_t m = t->ta09c +
                (uint32_t)(uint16_t)(int16_t)idx * 10u;
            int x3 = (int16_t)rd_be16(mem + m);
            int y4 = ((int16_t)rd_be16(mem + m + 2) >> 4) + 0x10;
            int z14 = (int16_t)rd_be16(mem + m + 8);
            uint32_t u5 = (uint32_t)(uint16_t)z14 | 0x10001u;

            append(&e, (uint16_t)(u5 & 0xFFFFu),
                   (uint16_t)(((uint32_t)(x3 >> 4) - 8u) * 0x20u &
                               SIS_MASK),
                   (uint16_t)((u5 >> 16) |
                              (((uint32_t)y4 * 0x20u) & SIS_MASK)));
            counted(&e, &status);
            u5 = (uint32_t)(uint16_t)z14 | 0x10003u;
            append(&e, (uint16_t)(u5 & 0xFFFFu),
                   (uint16_t)(((uint32_t)((x3 >> 4) & 0x1FF) << 5)),
                   (uint16_t)((u5 >> 16) |
                              (((uint32_t)y4 * 0x20u) & SIS_MASK)));
            counted(&e, &status);
        }
        ++n;
    }
    if (*count == 0) {
        *e.fa = 0;
    }
    return status;
}
