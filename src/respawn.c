/* Respawn chain: the $25FC2 link-closed set.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * Word arithmetic wraps the low 16 bits and signed compares
 * use the sign-extended word, matching the 68010 exactly.
 */
#include "respawn.h"

#include "membus.h"
#include "memmap.h"
#include "phys.h"
#include "rand.h"
#include "records.h"
#include "romdata.h"
#include "slots.h"

/* THE CELLS struct sis_respawn CARRIED FOR $1CABA AND $1CC62, reached
 * absolutely. Every one is an instruction literal in the routine that
 * reads it, and boardrespawn.c had already cited the instruction for
 * each - this only stops threading them.
 *
 * THE TILE PAIR IS THE DISPLAY BLOCK'S. $400696 and $400698 are outer
 * +$2C and +$2E, which records.h names tile_x and tile_y; $29CCE
 * reads the same two as whole words and $1881C as low bytes.
 *
 * $401C28 IS INSIDE sis_cells AND IS WRITTEN, NOT READ. It is
 * SIS_CELLS_ADDR + $118C, which is worth naming carefully: the same
 * expression was once used as the SUPPORT RANK TABLE base, where it
 * pointed at RAM instead of the $2398C ROM table and killed a marble
 * that should have ridden a tube down. Here it is correct - $1CABE
 * writes the four height words there and $1CC62 reads them back. */
#define RSP_TILE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x))
#define RSP_TILE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y))
#define RSP_SLOPE (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.slope))
#define RSP_SUB_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.sub_x))
#define RSP_GDELTA_0 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.gdelta_0))
#define RSP_GDELTA_1 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.gdelta_1))
#define RSP_HEIGHTS (SIS_CELLS_ADDR + 0x118Cu)

/* Thin wrappers over src/membus.h, matching the dchain move:
 * the byte assembly used to opt this TU out of
 * SIS_NATIVE_MEMBUS at every one of its 151 call sites.
 * Names stay so the diff stays reviewable; they inline
 * to one load or store. All call sites pass the image base,
 * so the plain base-plus-offset forms audit the true
 * address with no pointer-form subtlety. */
static inline uint16_t rsp_u16(const uint8_t *mem, uint32_t off)
{
    return rd_w(mem, off);
}

static inline int16_t rsp_s16(const uint8_t *mem, uint32_t off)
{
    return (int16_t)rd_w(mem, off);
}

static inline uint32_t rsp_u32(const uint8_t *mem, uint32_t off)
{
    return rd_l(mem, off);
}

static inline void rsp_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    wr_w(mem, off, v);
}

static inline void rsp_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    wr_l(mem, off, v);
}

/* The $1CC62 closure - sis_rcaba, rcaba_word and sis_rground - takes
 * no `mem` and reaches its 21 context cells through membus.h's at_*
 * accessors. The rest of this file still threads a base. */

/* THE LEVEL'S RESPAWN LIST, OUT OF OUR OWN DATA. sis_respawntab is a
 * C array of arrays now - see romdata.h - so this is an index and
 * nothing else.
 *
 * IT USED TO BE SIX BIG-ENDIAN LONGS AT $1EF1A, and the note that
 * stood here explained at length why the table could not be a C
 * pointer array: on the host those six entries are big-endian bytes
 * in a loaded image and an address means an offset into
 * sis_host_image, so a pointer read straight out of them would be
 * byte-swapped and rebased. All true, and all beside the point once
 * the data is C: then the compiler emits the pointers for whichever
 * target and there is no decode and no rebase to do. The constraint
 * was real only while we were reading Atari's bytes.
 *
 * THE LEVEL WORD IS STILL A READ, because it is RAM the game keeps.
 * The clamp is ours: the ROM indexes six longs with whatever the word
 * holds, and a C array deserves a bound that says so. */
static const struct sis_respawn_pt *rsp_points(int16_t level)
{
    unsigned int lv = (unsigned int)(uint16_t)level;

    if (lv >= SIS_RESPAWN_LEVELS)
        lv = 0;
    return sis_respawntab[lv];
}

/* Wrap a computed value to a signed word, as add.w/sub.w do. */
static int16_t rsp_wrap(int v)
{
    return (int16_t)(uint16_t)v;
}

/* Proximity metric: max + 3 * (min >> 3) on the word-wrapped
 * scaled gaps, compared unsigned against the radius. */
static int rsp_hit(uint32_t q, int x, int y, uint32_t r)
{
    int16_t dx = (int16_t)(uint16_t)(at_u16(q + 0x0C) - (uint16_t)x);
    int16_t dy;
    uint16_t ax;
    uint16_t ay;
    uint32_t m;

    if (dx < 0)
        dx = (int16_t)(-(int32_t)dx);
    if ((uint16_t)dx >> 3 > 3)
        return 0;
    dy = (int16_t)(uint16_t)(at_u16(q + 0x10) - (uint16_t)y);
    if (dy < 0)
        dy = (int16_t)(-(int32_t)dy);
    if ((uint16_t)dy >> 3 > 3)
        return 0;
    ax = (uint16_t)((uint16_t)dx * 16u);
    ay = (uint16_t)((uint16_t)dy * 16u);
    if (ax <= ay)
        m = (uint32_t)ay + 3u * (uint32_t)(ax >> 3);
    else
        m = (uint32_t)ax + 3u * (uint32_t)(ay >> 3);
    return m < r;
}

/* THE THREE ARRAYS ARE $17CB8's OWN, which is why five fields left
 * this signature at once. `nslots` and `base0` are $400396 and
 * $400018, `r2b` is sis_marbrec, `r3b` the four type-4 records inside
 * sis_cells at +$866 - the same base rom3.c has spelled that way for
 * board_rsp's `.foes` - and `idx` is the witness cell this commit
 * named sis_prox_idx. Each array keeps its own stride because each is
 * a different record type; records.h asserts all three sizes. */
/* `mem` IS GONE AND THE RECORD IS A TYPE. Every array here was already
 * this routine's own and reached absolutely; `mem` survived only as
 * the base for the status byte and the position pair, which at_b and
 * at_u16 reach the same way.
 *
 * THE RECORD IS AN IDENTITY AND NOTHING ELSE, which is the unusual
 * part and the reason the argument is a bare prefix pointer. $17CDA is
 * `cmpa.l D4,A1` and that is the ONLY use the routine makes of its
 * first argument: it walks the player array and skips the one entry
 * whose address matches, so no field of it is ever read. Taking a
 * struct sis_rec_head * says which kinds may be passed without
 * claiming the routine looks inside one.
 *
 * $17CBC reads it as a long and $17CC0, $17CC4 and the fourth read the
 * LOW WORDS of three more pushed longs, which is why the shim's x, y
 * and r are int32_t and narrow here. */
/* 0.99x planted - 707 ROM cycles against our 705 - and -O2 WAS
 * MEASURED AND REJECTED at 719, fourteen cycles worse. Three short
 * counted loops over absolute bases is a shape -Os already does well;
 * -O2 unrolls the status test and pays for it in the common case,
 * which is an early miss rather than a sweep to the end. */
int sis_rprox(const struct sis_rec_head *self, int x, int y, int r)
{
    unsigned int n = at_u16(SIS_NSLOTS_ADDR);
    uint32_t me = SIS_OFF(self);
    unsigned int i;
    uint32_t q;

    for (i = 0; i < n; i++) {
        q = SIS_SLOTS_ADDR + i * SIS_PLAYER_STRIDE;
        if (q == me || at_b(q + 0x18) == 0)
            continue;
        if (rsp_hit(q, x, y, (uint32_t)r)) {
            at_put32(SIS_PROX_IDX_ADDR, i);
            return 1;
        }
    }
    for (i = 0; i < 2; i++) {
        q = SIS_MARBREC_ADDR + i * SIS_MARBLE_STRIDE;
        if (at_b(q + 0x18) == 0)
            continue;
        if (rsp_hit(q, x, y, (uint32_t)r)) {
            at_put32(SIS_PROX_IDX_ADDR, i);
            return 2;
        }
    }
    for (i = 0; i < 4; i++) {
        q = SIS_CELLS_ADDR + 0x866u + i * 0x60u;
        if (at_b(q + 0x18) == 0)
            continue;
        if (rsp_hit(q, x, y, (uint32_t)r)) {
            at_put32(SIS_PROX_IDX_ADDR, i);
            return 4;
        }
    }
    return 0;
}

/* $1BAB2's own publish cells, the three words it writes before the
 * quantize. They are instruction literals in the routine - $1BACA is
 * `move.w (A0),(0x00400690).l` and the next two are the same shape -
 * and all three are display-block fields: $400690 is outer +$26,
 * which records.h's CT_ASSERT pins as pub.pub_x. */
#define RSP_PUB_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define RSP_PUB_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define RSP_PUB_NORM (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))

/* THE RECORD HEAD IS THE WHOLE ARGUMENT. $1BAB6 reads one long off
 * the stack into A1 and touches +$0C, +$10 and +$14 of it - pos_x,
 * pos_y and ground, every one inside the shared prefix - so this is
 * polymorphic over the kinds by construction, which is what its six
 * callers need: $15A12 hands it a marble, $251DE a player, $29CCE
 * whichever record the type switch is on.
 *
 * THE LATCH ORDER IS THE POINT, not an optimization. The tile pair is
 * read BEFORE sis_pubsplit and compared after, so the rebuild fires
 * exactly when the quantize moved the tile the point sits on. Fusing
 * the quantize in here - which this port did, as a private copy of
 * $1BB50 - would have made that comparison read our own arithmetic
 * instead of the shared cells the ROM compares. */
/* 0.93x against the ROM from a planted call, and -O2 WAS MEASURED AND
 * REJECTED: it takes it to 0.95x, ten cycles worse. There is no loop
 * here for it to work on - three word moves, a call and a compare -
 * and -Os already emits that straight line. */
void sis_rbab2(const struct sis_rec_head *h)
{
    int16_t a1 = at_s16(RSP_TILE_X);
    int16_t a4 = at_s16(RSP_TILE_Y);

    at_put16(RSP_PUB_X, rd_be16(h->pos_x));
    at_put16(RSP_PUB_Y, rd_be16(h->pos_y));
    at_put16(RSP_PUB_NORM, rd_be16(h->ground));
    sis_pubsplit();
    if (a1 != at_s16(RSP_TILE_X) || a4 != at_s16(RSP_TILE_Y))
        sis_rcaba();
}

/* One extent word: follow links at $800 and up until the
 * value drops below $1000. */
static uint16_t rcaba_word(uint16_t w)
{
    for (;;) {
        if (w >= 0x1000)
            break;
        if (w < 0x800)
            break;
        w = at_u16(SIS_RLINKS_ADDR + (uint32_t)(w & 0x7FEu));
    }
    return w;
}

void sis_rcaba(void)
{
    int16_t s = rsp_wrap((int)at_s16(RSP_TILE_Y) + 1 +
                         (int)at_s16(RSP_TILE_X) - 0x15);
    int16_t s9 = rsp_wrap(((int)s >> 1) + (0x15 - (int)at_s16(RSP_TILE_X)));
    uint32_t u = (uint32_t)(int32_t)s;
    uint32_t steps = (u & 1u) ? SIS_RSTEP1_ADDR : SIS_RSTEP0_ADDR;
    uint32_t a4 = (SIS_REFS_ADDR + (uint32_t)((int32_t)s * 2)) & 0xFFFFFFFFu;
    uint32_t pi = at_u32(SIS_LVLREC_ADDR);
    int16_t smax = at_s16(pi + 0x18);
    uint32_t out = RSP_HEIGHTS;
    int d3;

    for (d3 = 0; d3 < 4; d3++) {
        if (s < 0 || smax <= s) {
            unsigned int k;

            for (k = 0; k < 4; k++)
                at_put16(out + k * 2u, 0);
        } else {
            uint16_t u8 = (uint16_t)u & 0xFFu;
            int16_t s3 = s9;
            uint32_t a3;
            uint32_t v;
            uint16_t w;
            uint8_t db;

            if (u8 & 1u)
                s3 = rsp_wrap((int)s3 + 0x16);
            a3 = (SIS_PLAYFIELD_ADDR +
                  at_u16(SIS_RWINDOW_ADDR + (uint32_t)(u8 & 0xFEu))) &
                 0xFFFFFFFFu;
            db = at_b((uint32_t)((int32_t)SIS_RSHIFT_ADDR + (int32_t)s3) &
                      0xFFFFFFFFu);
            a3 = (a3 + (uint32_t)db - 2u) & 0xFFFFFFFFu;
            v = at_u32(a3);
            /* +$2C off the shift table is what boardrespawn.c wired
             * as `ed36` and noted had "no C reader" - it is this
             * expression, and $1ED0A + $2C is $1ED36. The field was
             * dead and is gone. */
            db = at_b((uint32_t)((int32_t)SIS_RSHIFT_ADDR + 0x2C +
                                 (int32_t)s3) &
                      0xFFFFFFFFu);
            v = (v >> (db & 63u)) & 0x7FEu;
            w = at_u16(at_u32(SIS_TSEARCH_BOUNDS_ADDR) + v);
            w = rcaba_word(w);
            if (w >= 0x1000 && w < 0xF000) {
                int16_t d0 = rsp_wrap((int)(w & 0x7Fu) - 0x40 +
                                      (int)at_s16(a4));
                int16_t d1 = (int16_t)(((int16_t)w >> 6) & 0x3E);
                uint16_t tv = at_u16(SIS_RBIAS_ADDR +
                                     (uint32_t)(uint16_t)d1);
                unsigned int k;

                if (tv == 0x1000)
                    d1 = 0;
                else
                    d1 = rsp_wrap((int)d0 - (int)(int16_t)tv);
                for (k = 0; k < 4; k++) {
                    if (w & (uint16_t)(0x1000u << k))
                        at_put16(out + k * 2u, (uint16_t)d0);
                    else
                        at_put16(out + k * 2u, (uint16_t)d1);
                }
            } else if (w >= 0xF000) {
                int16_t d = rsp_wrap((int)(w & 0x7Fu) - 0x40 +
                                     (int)at_s16(a4));
                unsigned int k;

                for (k = 0; k < 4; k++)
                    at_put16(out + k * 2u, (uint16_t)d);
            } else if (w == 0) {
                unsigned int k;

                for (k = 0; k < 4; k++)
                    at_put16(out + k * 2u, 0);
            } else {
                uint32_t a0 = (at_u32(pi) + w) & 0xFFFFFFFFu;
                int16_t sv = rsp_wrap((int)at_s16(a4) - 0x80);
                unsigned int k;

                for (k = 0; k < 4; k++) {
                    uint8_t b = at_b((a0 + k) & 0xFFFFFFFFu);

                    if (b == 0)
                        at_put16(out + k * 2u, 0);
                    else
                        at_put16(out + k * 2u,
                                 (uint16_t)rsp_wrap((int)sv + b));
                }
            }
        }
        {
            int16_t step0 = at_s16(steps);
            int16_t step1;
            int32_t step2;
            int32_t dw;

            steps += 2u;
            s9 = rsp_wrap((int)s9 + (int)step0);
            step1 = at_s16(steps);
            steps += 2u;
            s = rsp_wrap((int)s + (int)step1);
            u = (uint32_t)(int32_t)s;
            dw = rsp_wrap((int)step1 + (int)step1);
            a4 = (a4 + (uint32_t)dw) & 0xFFFFFFFFu;
            step2 = at_s16(steps);
            steps += 2u;
            out = (out + (uint32_t)step2 + 8u) & 0xFFFFFFFFu;
        }
    }
}

/* THE FOUR HEIGHT WORDS $1CC62 READS BACK, each spelled as its own
 * offset into sis_cells because that is how the ROM holds them -
 * four flat literals - and NOT as displacements off RSP_HEIGHTS.
 * They do fall inside the block $1CABE writes, but that routine
 * advances its pointer by `*psVar14 + 8` between groups rather than
 * striding a flat array, so deriving these from the base would be
 * inventing a structure the writer does not have. */
#define RSP_H_C2C (SIS_CELLS_ADDR + 0x1190u) /* $401C2C */
#define RSP_H_C36 (SIS_CELLS_ADDR + 0x119Au) /* $401C36 */
#define RSP_H_C38 (SIS_CELLS_ADDR + 0x119Cu) /* $401C38 */
#define RSP_H_C42 (SIS_CELLS_ADDR + 0x11A6u) /* $401C42 */

int32_t sis_rground(int rebuild)
{
    int16_t g4;
    int16_t g6;
    int32_t c13;

    if (rebuild)
        sis_rcaba();
    if (at_s16(RSP_SLOPE) == 0) {
        g4 = rsp_wrap((int)at_s16(RSP_H_C38) - (int)at_s16(RSP_H_C42));
        g6 = rsp_wrap((int)at_s16(RSP_H_C36) - (int)at_s16(RSP_H_C38));
    } else {
        g4 = rsp_wrap((int)at_s16(RSP_H_C36) - (int)at_s16(RSP_H_C2C));
        g6 = rsp_wrap((int)at_s16(RSP_H_C2C) - (int)at_s16(RSP_H_C42));
    }
    at_put16(RSP_GDELTA_0, (uint16_t)g4);
    at_put16(RSP_GDELTA_1, (uint16_t)g6);
    c13 = (int32_t)at_s16(RSP_H_C42) << 16;
    /* `m69e` and `m69e + 2` are the display block's sub_x and sub_y,
     * which is why the port only ever needed one of them. */
    return (int32_t)(((int32_t)g4 * (int32_t)at_s16(RSP_SUB_X) +
                      (int32_t)g6 * (int32_t)at_s16(RSP_SUB_X + 2u)) *
                         0x2000 +
                     c13);
}

/* -O2 AND IT IS EARNED, unlike sis_rbab2's: 0.86x to 0.78x, 90
 * cycles. The difference between the two is the pack - six signed
 * word reads off the same two cells, folded into one expression -
 * where -O2 keeps the display pair in registers instead of reloading
 * each absolute. sis_rbab2 has nothing of the kind and got worse. */
__attribute__((optimize("O2")))
void sis_rscroll(struct sis_scroll_rec *r, int flag)
{
    int16_t s2;
    int16_t d4;
    int32_t avg;
    int16_t d2;
    uint32_t i;

    if (flag) {
        at_put16(RSP_TILE_Y, 0xFFFFu);
        at_put16(RSP_TILE_X, 0xFFFFu);
    }
    sis_rbab2(&r->h);
    s2 = (int16_t)rd_be16(r->h.ground);
    if ((r->cls == 0x2F || r->cls == 0x30 || r->cls == 0x31) &&
        (at_s16(RSP_PUB_X) & 1)) {
        int32_t d0 = (int32_t)rd_be32(r->h.vel_x);

        if (d0 < 0)
            d0 = -d0;
        if (d0 > 0x4000)
            s2 = rsp_wrap((int)s2 + 2);
    }
    d4 = rsp_wrap((int)at_s16(RSP_PUB_Y) - (int)at_s16(RSP_PUB_X) + 0x88);
    avg = ((int32_t)at_s16(RSP_PUB_X) + (int32_t)at_s16(RSP_PUB_Y)) >> 1;
    d2 = rsp_wrap((int)at_s16(SIS_H97E_ADDR) + (int)s2 + 0x54 -
                  (int)(uint16_t)avg);
    i = ((uint32_t)(uint16_t)d4 << 16) | (uint32_t)(uint16_t)d2;
    if (i != rd_be32(r->hist[0]) && i != rd_be32(r->hist[1])) {
        wr_be32(r->hist[2], rd_be32(r->hist[1]));
        wr_be32(r->hist[1], rd_be32(r->hist[0]));
        wr_be32(r->hist[0], i);
    }
}

/* THE PER-LEVEL RESPAWN TABLE IS THIS ROUTINE'S OWN, like $262B2's:
 * the level word selects a pointer out of sis_respawntab and the
 * three result cells are sis_respawn_x, sis_respawn_y and
 * sis_respawn_attr. `state`, `tab1e`, `g462`, `g466` and `g472` were
 * those five. */
/* -O2 AND IT IS THE BIGGEST WIN ANY ROUTINE HERE HAS TAKEN: 1.06x to
 * 0.79x planted, 9049 cycles down to 6769 against the ROM's 8473. It
 * carries $262B2 with it, 0.84x to 0.82x, because that one calls this
 * one first. The shape is why - a walk over a point list, up to 144
 * entries, with a group compare and a scaled metric per entry, where
 * -Os reloads the record's search pair every iteration and -O2 keeps
 * it in registers across the loop. Same reason it LOST on sis_rprox,
 * whose loops exit early. */
__attribute__((optimize("O2")))
void sis_rnear(const struct sis_player_rec *rec)
{
    int16_t s = at_s16(SIS_LEVEL_ADDR);
    /* The ROM byte is a deliberately signed group id, matching the
     * 68010's move.b/ext.w read of the same field at $2639A. */
    int16_t c1 = (int8_t)rec->respawn_group; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
    int32_t best = 0x300;
    const struct sis_respawn_pt *p = rsp_points(s);

    for (; p->tile_x != 0xFF; p++) {
        if ((int16_t)p->attr == c1) {
            int16_t u5 = rsp_wrap((int)(int16_t)rd_be16(rec->search_x) -
                                  (int)p->tile_x);
            int16_t u6 = rsp_wrap((int)(int16_t)rd_be16(rec->search_y) -
                                  (int)p->tile_y);
            int32_t m;
            uint16_t up = (uint16_t)(u5 < 0 ? -(int32_t)u5 : u5);
            uint16_t uq = (uint16_t)(u6 < 0 ? -(int32_t)u6 : u6);
            uint16_t xp = (uint16_t)(up * 16u);
            uint16_t xq = (uint16_t)(uq * 16u);

            if (xp <= xq)
                m = (int32_t)xq + 3 * (int32_t)(uint16_t)(xp >> 3);
            else
                m = (int32_t)xp + 3 * (int32_t)(uint16_t)(xq >> 3);
            if (sis_rprox(&rec->h, (int)(p->tile_x * 8u + 4u),
                          (int)(p->tile_y * 8u + 4u), 0x180) == 0 &&
                m < best) {
                at_put32(SIS_RESPAWN_X_ADDR,
                         (uint32_t)(p->tile_x * 8u + 4u));
                at_put32(SIS_RESPAWN_Y_ADDR,
                         (uint32_t)(p->tile_y * 8u + 4u));
                at_putb(SIS_RESPAWN_ATTR_ADDR, p->attr);
                best = m;
            }
        }
    }
}

void sis_rfind(const struct sis_player_rec *rec)
{
    int16_t s = at_s16(SIS_LEVEL_ADDR);
    const struct sis_respawn_pt *first = rsp_points(s);
    const struct sis_respawn_pt *p = first;
    uint8_t u5;

    at_put32(SIS_RESPAWN_X_ADDR, 0);
    at_put32(SIS_RESPAWN_Y_ADDR, 0);
    /* $FF IS THE SENTINEL, cleared before the search and tested
     * after: $262CE writes it through A4 and $262DA compares against
     * it to decide whether sis_rnear already found a point. */
    at_putb(SIS_RESPAWN_ATTR_ADDR, 0xFF);
    sis_rnear(rec);
    if (at_b(SIS_RESPAWN_ATTR_ADDR) != 0xFF)
        return;
    /* FORWARD TO THE TERMINATOR, THEN BACKWARDS PAST THE FIRST ENTRY.
     * $262FC..$26304 find the $FF and $26312 compares against
     * `first - 1`, so the walk visits every entry in reverse and ends
     * one BEFORE the array - which is why the bound is a pointer
     * comparison and not a count. */
    while (p->tile_x != 0xFF)
        p++;
    u5 = rec->respawn_group;
    if (u5 != 0)
        u5 = (uint8_t)(u5 - 1u);
    for (; p != first - 1; p--) {
        if (sis_rprox(&rec->h, (int)(p->tile_x * 8u + 4u),
                      (int)(p->tile_y * 8u + 4u), 0x180) == 0 &&
            p->attr == u5) {
            at_put32(SIS_RESPAWN_X_ADDR,
                     (uint32_t)(p->tile_x * 8u + 4u));
            at_put32(SIS_RESPAWN_Y_ADDR,
                     (uint32_t)(p->tile_y * 8u + 4u));
            at_putb(SIS_RESPAWN_ATTR_ADDR, p->attr);
            return;
        }
    }
}

/* NO `mem` AND NO SLOT OFFSET, and every address it used to take from
 * the context is an absolute in the routine itself: $25928 and $25936
 * are `move.l (0x00400462).l` and `(0x00400466).l`, $25946 and $2594C
 * write $400698 and $400696, and $25966 is
 * `move.b (0x00400472).l,(0x1b,A2)`. $2591C reads the record at
 * `(0x8,SP)` and every one of its callees is handed A2 and nothing
 * else.
 *
 * THE TWO WINDROSE TABLES ARE THE ROM'S TOO, $1D3F4 and $1D3FC as
 * immediates inside $25B40, which is why they are spelled here the way
 * rom3_25b40 already spells them rather than taken from the context.
 *
 * `t` STAYS FOR ONE FORWARD, sis_scriptereq's `req` sub-context. */
#define RSP_TILE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x))
#define RSP_TILE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y))

void sis_rsetup(struct sis_player_rec *rec, const struct sis_respawn *t)
{
    sis_rfind(rec);
    wr_be32(rec->h.pos_x, at_u32(SIS_RESPAWN_X_ADDR) << 16);
    wr_be32(rec->h.pos_y, at_u32(SIS_RESPAWN_Y_ADDR) << 16);
    /* $400698 AND $400696 ARE THE PUBLISHED TILE PAIR, outer +$2E and
     * +$2C, which records.h asserts and collide.c spells the same way
     * as CL_TILE_Y and CL_TILE_X. $FFFF invalidates them so the
     * quantize below republishes. */
    at_put16(RSP_TILE_Y, 0xFFFFu);
    at_put16(RSP_TILE_X, 0xFFFFu);
    sis_rbab2(&rec->h);
    wr_be32(rec->h.ground, (uint32_t)sis_rground(0));
    rec->h.spawn_attr = at_b(SIS_RESPAWN_ATTR_ADDR);
    wr_be32(rec->h.unk_08, 0);
    wr_be32(rec->h.vel_y, 0);
    wr_be32(rec->h.vel_x, 0);
    rec->drag = 0;
    rec->support_state = 0;
    rec->cls = 0;
    wr_be32(rec->unk_22 + 4, 0);
    wr_be32(rec->unk_22, 0);
    sis_windrose(rec, (const int8_t *)SIS_AT(0x1D3F4u),
                 (const int8_t *)SIS_AT(0x1D3FCu));
    sis_rscroll((struct sis_scroll_rec *)rec, 0);
    sis_scriptereq(rec, &t->req);
}

/* NO `mem` AND NO SLOT OFFSET, and the four context fields it read are
 * two ROM immediates and the sound seam: $25BF2 is
 * `move.l #0x20fde,(0x5a,A2)` and $25C1C is `#0x21062`, which were
 * `anim0` and `scr062`, and `dis`/`latch` are map cells. $25BB0 reads
 * the record at `(0x8,SP)` and $25BB4 the sub-op byte at `(0xf,SP)`.
 *
 * `t` STAYS FOR ONE FORWARD, sis_rsetup's, which keeps it for
 * sis_scriptereq's sub-context alone.
 *
 * ONE READ IS MISSING ON PURPOSE: $25BD4 does
 * `move.w (0x20,A2),D0w; andi.w #-0x1,D0w` and then throws D0 away -
 * the mask is `#$FFFF`, so it is a dead load of the record's +$20 with
 * no side effect on a 68010. Reproducing it would add a read the
 * oracle would have to excuse.
 *
 * 0.90x ON SUB-OP 4, 36,597 cycles against the ROM's 40,367 - the
 * deepest planted call in cycles_planted, since the arm runs the whole
 * level-entry setup under it. -O2 MEASURED AT 36,603 - six cycles the
 * WRONG way on 36,597, which is noise either way: the cost is almost
 * entirely in sis_rsetup's callees, each of which carries its own
 * attribute decision, and this routine's own body is nine stores and a
 * three-way compare. Left off. */
void sis_rspawn(struct sis_player_rec *rec, int sub,
                const struct sis_respawn *t)
{
    wr_be32(rec->h.vel_y, 0);
    wr_be32(rec->h.vel_x, 0);
    if ((int8_t)rec->h.mode == 6)
        rec->h.status = 3;
    if (sub == 2) {
        sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x38);
        rec->script_count = 0;
        rec->script_limit = 2;
        wr_be32(rec->script_5A, 0x00020FDEu);
        rec->drag = 2;
        rec->h.mode = 2;
    } else if (sub == 9) {
        rec->script_count = 0;
        rec->script_limit = 4;
        wr_be32(rec->script_5A, 0x00021062u);
        rec->h.mode = 9;
    } else if (sub == 4) {
        sis_rsetup(rec, t);
        if (rec->unk_57 == 0x65)
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x3C);
        else
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x3D);
        wr_be32(rec->script_5A, 0);
        rec->h.mode = 4;
        wr_be16(rec->respawns,
                (uint16_t)(rd_be16(rec->respawns) + 1u));
    }
}

/* NO `mem` AND THE RECORD IS A TYPE. This took a base and an offset
 * while already casting `(struct sis_player_rec *)(mem + slot)` four
 * times for sis_rspawn and once for sis_killslot, so the record was
 * the argument all along. The only thing the raw address is still
 * needed for is the base0 comparison that decides `player`, which
 * SIS_OFF answers. */
void sis_ranim(struct sis_player_rec *rec, int d,
               const struct sis_respawn *t)
{
    uint32_t slot = SIS_OFF(rec);
    int saved = (int)(int8_t)rec->h.mode;
    int player = slot == t->base0 || slot == t->base0 + 0xE2u;
    int16_t sv;

    if (player) {
        if ((int8_t)rec->h.mode == 6)
            rec->h.status = 3;
        rec->h.mode = 1;
    } else {
        rec->h.mode = 0x24;
    }
    sv = rsp_wrap((int)(int8_t)rec->unk_57 + (int)(int16_t)(uint16_t)d);
    if (sv > 0x7F)
        sv = 0x7F;
    rec->unk_57 = (uint8_t)sv;
    if (player) {
        int32_t mid = (int32_t)(int8_t)rec->drag +
                      (((int32_t)(int8_t)rec->unk_57 -
                        (int32_t)(int8_t)rec->drag) >> 1);

        if (mid > 0x1F) {
            int16_t w = (int16_t)rd_be16(rec->scr_y);

            if (saved == 1 || saved == 5) {
                sis_diesound();
                rec->script_count = 0;
                rec->drag = 1;
                rec->script_limit = 2;
                wr_be32(rec->script_5A, t->scr_fd2);
                if (w > -0x10 && w < 0xF0)
                    sis_rspawn(rec, 2, t);
                else {
                    rec->unk_57 = 100;
                    sis_rspawn(rec, 4, t);
                }
            } else if (w > -0x10 && w < 0xF0) {
                sis_rspawn(rec, 2, t);
            } else {
                rec->unk_57 = 100;
                sis_rspawn(rec, 4, t);
            }
        } else {
            if (saved == 1)
                return;
            rec->script_count = 0;
            rec->script_limit = 2;
            wr_be32(rec->script_5A, t->scr_faa);
            sis_sound(t->dis, t->latch, 0x39);
        }
    } else {
        rec->drag =
            (uint8_t)((uint32_t)rec->drag + (uint32_t)(uint8_t)d);
        if ((int8_t)rec->drag > 0x50 ||
            (int16_t)(uint16_t)d > 0x1F) {
            /* 0, 1 AND THE PORT HAD IT BACKWARDS. $25DD0 pushes
             * `clr.l` then `pea $0001`, byte for byte the same pair as
             * $1BFCA, which sis_bc88 reads as 0, 1. The first push is
             * the one $15BDC tests before `clr.b $18(a0)`, so it is
             * clear; this site does not clear - the `= 2` below is what
             * sets the status - and it DOES grant. */
            sis_killslot(&rec->h, 0, 1);
            rec->h.status = 2;
            sis_rspawn(rec, 2, t);
        }
    }
}

/* NO `mem` AND THE RECORD IS A TYPE, the same move sis_ranim took and
 * for the same reason: it was already casting to a player record to
 * call sis_rspawn. The +$62/+$66/+$67 trio is `effect`, `effect_tick`
 * and `effect_on` now - records.h carries the two witnesses. */
void sis_rstep(struct sis_player_rec *rec, const struct sis_respawn *t)
{
    uint32_t slot = SIS_OFF(rec);

    if ((int8_t)rec->h.mode == 2) {
        uint32_t sc = rd_be32(rec->script_5A);

        if (t->anim0 < sc && sc < t->anim0 + 0x80u) {
            int16_t idx = (int16_t)(uint16_t)((sc - t->anim0) >> 2);

            if (idx > 9) {
                rec->effect_tick = (uint8_t)(rec->effect_tick + 1u);
                if (rec->effect_tick == 1) {
                    rec->effect_tick = 0;
                    wr_be32(rec->effect, rd_be32(rec->effect) + 4u);
                }
            }
        }
    }
    rec->script_count = (uint8_t)(rec->script_count + 1u);
    if ((int8_t)rec->script_limit > (int8_t)rec->script_count)
        return;
    rec->script_count = 0;
    wr_be32(rec->script_5A, rd_be32(rec->script_5A) + 4u);
    if ((int8_t)rec->h.mode == 2) {
        int16_t idx = (int16_t)(uint16_t)(((rd_be32(rec->script_5A) -
                                            t->anim0) & 0xFFFFFFFFu) >> 2);

        if (idx == 9) {
            wr_be32(rec->effect, t->scr_15f);
            rec->effect_tick = 0;
            rec->effect_on = 1;
            sis_sound(t->dis, t->latch, 0x5F);
        }
    }
    if ((int32_t)at_u32(rd_be32(rec->script_5A)) == -1) {
        int mode = (int)(int8_t)rec->h.mode;

        if (mode == 1 || mode == 5) {
            rec->script_count = 0;
            rec->script_limit = 2;
            /* $26094's ble goes to $260AC, which plants
             * $20FD2 - so a +0x56 at or under 6 takes scr_fd2
             * and only one above it takes scr_fb6. */
            if ((int8_t)rec->drag <= 6)
                wr_be32(rec->script_5A, t->scr_fd2);
            else
                wr_be32(rec->script_5A, t->scr_fb6);
        } else if (mode == 2) {
            int f = (int)(int8_t)rec->drag;

            if (f == 0) {
                rec->script_count = 0;
                rec->script_limit = 2;
                wr_be32(rec->script_5A, t->scr_fd2);
                rec->drag = 1;
            } else if (f == 1) {
                sis_diesound();
                sis_rspawn(rec, 2, t);
            } else {
                int is_player = slot == t->base0 ||
                                slot == t->base0 + 0xE2u;

                rec->effect_on = 0;
                if (is_player)
                    wr_be16(rec->desc[0], 0);
                if ((int8_t)rec->h.status == 2) {
                    rec->h.status = 0;
                    sis_unqueue(is_player ? 1 : 2,
                                (int)(int8_t)rec->h.index);
                } else {
                    rec->unk_57 = 0x65;
                    sis_rspawn(rec, 4, t);
                }
            }
        } else {
            rec->unk_57 = 0x65;
            sis_rspawn(rec, 4, t);
        }
    }
}

/* Palette rebuild: 8 records of 32 bytes at the palette
 * base, each headed 0xAFFF/0xCFC0 with three words from
 * the even or odd table selected by rand(2). Group i of
 * each table sits 12 bytes past group 0 (FUN_00026CFA).
 * Both this and the scatter below land in .text.atl:
 * chunk D holds the rest of respawn.o and has no room
 * left, so sys1.ld deals these two a slice of the
 * first-pass slack. */
SIS_PLACE(".text.atl")
static void rsp_palfire(uint8_t *mem, const struct sis_18cd2 *t,
                        uint16_t *state)
{
    uint32_t out = t->pal;
    int i;

    for (i = 0; i < 8; i++) {
        uint32_t tab = (sis_rand(state, 2u) != 0) ? t->ptab1 :
                                                     t->ptab0;
        uint32_t src = tab + (uint32_t)i * 12u;

        rsp_put16(mem, out, 0xAFFFu);
        rsp_put16(mem, out + 2u, 0xCFC0u);
        rsp_put16(mem, out + 4u, rsp_u16(mem, src));
        rsp_put16(mem, out + 6u, rsp_u16(mem, src + 2u));
        rsp_put16(mem, out + 8u, rsp_u16(mem, src + 4u));
        out += 0x20u;
    }
}

SIS_PLACE(".text.atl")
void sis_18cd2(uint8_t *mem, int count, int flavor,
               const struct sis_18cd2 *t)
{
    uint16_t state = rsp_u16(mem, t->randst);
    uint32_t rec = t->arec;
    int i;

    if (flavor == -1)
        rsp_palfire(mem, t, &state);
    for (i = 0; i < count; i++) {
        int16_t v;

        rsp_put16(mem, rec,
                  (uint16_t)(((uint16_t)sis_rand(&state, 0x100u) +
                               0x24u) *
                              0x10u));
        rsp_put16(mem, rec + 2u,
                  (uint16_t)(((uint16_t)sis_rand(&state, 0x80u) +
                               0x30u) *
                              0x10u));
        v = (int16_t)((int16_t)sis_rand(&state, 0x60u) - 0x30);
        if (v < 0)
            v = (int16_t)(v - 0x10);
        else
            v = (int16_t)(v + 0x10);
        rsp_put16(mem, rec + 4u, (uint16_t)v);
        v = (int16_t)((int16_t)sis_rand(&state, 0x60u) - 0x30);
        if (v < 0)
            v = (int16_t)(v - 0x10);
        else
            v = (int16_t)(v + 0x10);
        rsp_put16(mem, rec + 6u, (uint16_t)v);
        if (flavor < 0) {
            uint16_t bound = (flavor == -1) ? 8u : 2u;

            rsp_put16(mem, rec + 8u,
                      (uint16_t)((uint16_t)sis_rand(&state, bound)
                                 << 11));
        } else {
            rsp_put16(mem, rec + 8u,
                      (uint16_t)((uint16_t)flavor << 11));
        }
        sis_spawnrec(0x2C, i, &t->spawn);
        rec += 10u;
    }
    rsp_put16(mem, t->randst, state);
    mem[t->count] = (uint8_t)count;
}
