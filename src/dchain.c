#include "dchain.h"
#include "records.h"

#include <stddef.h>

#include "membus.h"
#include "memmap.h"
#include "rand.h"
#include "script.h"
#include "slots.h"

/* Wrap a computed value to a signed word, matching the
 * 68010 word arithmetic exactly. */
static int16_t dchain_wrap(int v)
{
    return (int16_t)(uint16_t)v;
}

/* Thin wrappers over src/membus.h, matching the t6g move:
 * the byte assembly used to opt this TU out of
 * SIS_NATIVE_MEMBUS at every one of its 176 call sites.
 * Names stay so the diff stays reviewable; they inline
 * to one load or store. */
/* THE FOUR dchain_* WRAPPERS ARE GONE, and with them the last reason
 * this file threaded a base. They were rd_w/rd_l/wr_w/wr_l over a
 * base-plus-offset pair, and all 83 call sites were reaching an
 * ABSOLUTE address through a base a caller had handed in; membus.h's
 * at_* set says the same thing without it. */

/* NO CONTEXT AND NO `mem`, and the routine is seven instructions:
 * $1BB08 takes one record pointer off the stack, moves its pos_x and
 * pos_y words to $400690 and $400692 - both instruction literals, the
 * same two $1BAB2 and $1BB28 write - and calls the quantize. The
 * `g690`/`g692` a context was handing it could only ever have been
 * those two cells, and four test fixtures were pointing them
 * somewhere else while the quantize behind them read the real
 * block. */
/* 0.85x against the ROM from a planted call, and -O2 CHANGED NOTHING
 * AT ALL - the same 311 cycles - so there is no attribute here. Two
 * word moves and a call leave it nothing to do. */
void sis_1bb08(const struct sis_rec_head *h)
{
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x),
             (uint16_t)h->pos_x.w.whole);
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y),
             (uint16_t)h->pos_y.w.whole);
    sis_pubsplit();
}

/* $1BBAA's seven cells. NO CONTEXT and NO `mem`, so rom3_1bbaa is one
 * jmp: every one is a fact about the board, and the proof is that
 * board_rsp.c's board_arm held the SAME seven as rom3.c's rom3_arm,
 * spelled as literals where the other spelled them as map names -
 * 0x400394 against SIS_LEVEL_ADDR, 0x400396 against SIS_NSLOTS_ADDR,
 * 0x400018 against SIS_SLOTS_ADDR, and the four ROM tables identical
 * in both. */
#define ARM_STATE SIS_LEVEL_ADDR      /* $1BBAE, and again at $1BBCA */
#define ARM_FLAG 0x40076Cu            /* $1BBC0 tst, $1BC32 clear */
#define ARM_THRESH 0x24A94u           /* $1BBD0, a byte per state */
#define ARM_CLASSES 0x24AAEu          /* $1BBB6, a long per state */
#define ARM_COUNT SIS_NSLOTS_ADDR     /* $1BC60 and $1BC78 bounds */
#define ARM_CMP 0x400444u             /* $1BBDA compare byte */
#define ARM_BASE SIS_SLOTS_ADDR       /* $1BBEC, stride $E2 */

void sis_1bbaa(void)
{
    uint32_t state = (uint32_t)at_u16(ARM_STATE);
    uint32_t head;
    int n;
    int i;
    int fired = 0;

    if (at_b(ARM_FLAG) == 0)
        return;
    /* Unsigned gate: the ROM branches away on lower-or-same. */
    if (at_b(ARM_THRESH + state) <= at_b(ARM_CMP))
        return;
    head = at_u32(ARM_CLASSES + state * 4u);
    if (at_b(head) == 0xFFu)
        return;
    /* The ROM walks a wrapping byte counter against the count
     * word, so counts past a byte wrap hang it the way the
     * $15BD0 count does; the port iterates the count and
     * terminates instead. */
    n = (int)(int16_t)at_u16(ARM_COUNT);
    for (i = 0; i < n; i++) {
        uint32_t s = ARM_BASE + (uint32_t)i * 0xE2u;
        uint32_t q;

        if (at_b(s + 0x18u) != 1 || at_b(s + 0x1Au) != 0)
            continue;
        if (!((int16_t)at_u16(s + 0x6Au) > 2 &&
              (int16_t)at_u16(s + 0x6Au) < 7))
            continue;
        q = head;
        while (at_b(q) != 0xFFu) {
            if (at_b(q) == at_b(s + 0x1Bu)) {
                fired = 1;
                break;
            }
            q++;
        }
    }
    if (!fired)
        return;
    *SIS_AT(ARM_FLAG) = 0;
    for (i = 0; i < n; i++) {
        uint32_t s = ARM_BASE + (uint32_t)i * 0xE2u;

        if (at_b(s + 0x18u) == 1)
            *SIS_AT(s + 0xCBu) = 1;
    }
}

/* One $17934 candidate publish: expand the entry bytes
 * into the shared words, quantize, and fold the rebuilt
 * ground into the scroll metric. */
static int16_t gprox_fold(uint32_t a3, const struct sis_17934 *t)
{
    const struct sis_respawn *r = &t->rsp;
    uint16_t gx = (uint16_t)((uint16_t)at_b(a3) * 8u + 4u);
    uint16_t gy = (uint16_t)((uint16_t)at_b(a3 + 1u) * 8u + 4u);
    int16_t avg;
    int32_t ground;
    int16_t ghi;
    int16_t s;

    at_put16(r->g690, gx);
    at_put16(r->g692, gy);
    sis_pubsplit();
    ground = sis_rground(1);
    ghi = (int16_t)(ground >> 16);
    avg = (int16_t)(((int32_t)(int16_t)gx + (int32_t)(int16_t)gy) >> 1);
    s = dchain_wrap((int)ghi + (int)at_u16(r->h97e));
    s = dchain_wrap((int)s + 0x54);
    return dchain_wrap((int)s - (int)avg);
}

/* NO `mem`: every address is a context cell or a record address, and
 * all of them are absolute. */
void sis_17934(uint32_t slot, const struct sis_17934 *t)
{
    const struct sis_respawn *r = &t->rsp;
    int idx = 1 - (int)(int8_t)at_b(slot + 0x19u);
    uint32_t rec =
        at_u32(SIS_EXTAB_T1_ADDR + (uint32_t)((int32_t)idx * 4));
    int16_t state = (int16_t)at_u16(r->state);
    int cls = (int)(int8_t)at_b(rec + 0x1Bu);
    int16_t upper = (int16_t)at_u16(rec + 0x20u);
    int16_t lower;
    uint32_t head;
    uint32_t a3;
    int16_t s;
    int found = 0;

    if (upper > (int16_t)at_u16(t->hi))
        upper = (int16_t)at_u16(t->hi);
    else if (upper < (int16_t)at_u16(t->lo))
        upper = (int16_t)at_u16(t->lo);
    if (state == 4) {
        lower = dchain_wrap((int)upper - 0x40);
        upper = dchain_wrap((int)upper + 0x20);
    } else {
        lower = dchain_wrap((int)upper - 0x20);
        if ((state == 1 && (cls == 0x0C || cls == -1)) ||
            (state == 2 && (cls > 8 || cls == -1)))
            upper = dchain_wrap((int)upper + 0xA0);
        else
            upper = dchain_wrap((int)upper + 0x40);
    }
    if (at_b(slot + 0x19u) != 0)
        head = at_u32(t->d92 + (uint32_t)state * 4u);
    else
        head = at_u32(t->d62 + (uint32_t)state * 4u);
    a3 = head;
    while (at_b(a3) != 0xFFu) {
        if (at_b(a3) == at_b(rec + 0x1Bu)) {
            found = 1;
            break;
        }
        a3++;
    }
    at_put32(r->g462, 0);
    at_put32(r->g466, 0);
    *SIS_AT(r->g472) = 0xFFu;
    if (found) {
        a3 = at_u32(t->e1a + (uint32_t)state * 4u);
        while (at_b(a3) != 0xFFu) {
            if (at_b(a3 + 2u) == at_b(rec + 0x1Bu)) {
                uint16_t gx = (uint16_t)((uint16_t)at_b(a3) * 8u + 4u);
                uint16_t gy =
                    (uint16_t)((uint16_t)at_b(a3 + 1u) * 8u + 4u);

                s = gprox_fold(a3, t);
                if (sis_rprox((const struct sis_rec_head *)(const void *)(SIS_AT(slot)),
                              (int)gx, (int)gy, 0x180) == 0 &&
                    s < upper && lower < s) {
                    at_put32(r->g462, (uint32_t)(int32_t)(int16_t)gx);
                    at_put32(r->g466, (uint32_t)(int32_t)(int16_t)gy);
                    *SIS_AT(r->g472) = at_b(a3 + 2u);
                    upper = s;
                }
            }
            a3 += 4u;
        }
    }
    if (at_b(r->g472) == 0xFFu) {
        uint16_t la = 0;
        uint16_t l10 = 0;
        uint8_t cl = 0;

        a3 = at_u32(t->e1a + (uint32_t)state * 4u);
        while (at_b(a3) != 0xFFu) {
            int hit = 0;
            uint32_t q = head;
            while (at_b(q) != 0xFFu) {
                if (at_b(a3 + 2u) == at_b(q)) {
                    hit = 1;
                    break;
                }
                q++;
            }
            {
                uint16_t gx = (uint16_t)((uint16_t)at_b(a3) * 8u + 4u);
                uint16_t gy =
                    (uint16_t)((uint16_t)at_b(a3 + 1u) * 8u + 4u);

                s = gprox_fold(a3, t);
                if (la == 0 && s < 0xE8 && 8 < s) {
                    la = gx;
                    l10 = gy;
                    cl = at_b(a3 + 2u);
                }
                if (sis_rprox((const struct sis_rec_head *)(const void *)(SIS_AT(slot)),
                              (int)gx, (int)gy, 0x180) == 0 &&
                    s < upper && lower < s && hit) {
                    at_put32(r->g462, (uint32_t)(int32_t)(int16_t)gx);
                    at_put32(r->g466, (uint32_t)(int32_t)(int16_t)gy);
                    *SIS_AT(r->g472) = at_b(a3 + 2u);
                    upper = s;
                }
            }
            a3 += 4u;
        }
        if (at_u32(r->g462) == 0) {
            at_put32(r->g462, (uint32_t)(int32_t)(int16_t)la);
            at_put32(r->g466, (uint32_t)(int32_t)(int16_t)l10);
            *SIS_AT(r->g472) = cl;
        }
    }
}

int sis_132e0(uint32_t slot)
{
    uint32_t cur;
    int hit = 0;

    cur = drv_frame_cur(slot) + 4u;
    if (drv_flag1e(slot) != 0)
        cur += 4u;
    drv_set_frame_cur(slot, cur);
    if ((int32_t)at_u32(cur) == -1) {
        hit = 1;
        if (rec_mode(slot) == 2)
            drv_set_frame_cur(slot, drv_head(slot));
        else
            drv_set_frame_cur(slot, drv_head_alt(slot));
        if (drv_countdown(slot) == 0) {
            hit = 0;
        } else {
            drv_set_countdown(slot, (uint16_t)(drv_countdown(slot) - 1u));
            if (drv_countdown(slot) != 0)
                hit = 0;
        }
    }
    return hit;
}

/* One $13068 countdown cell: tick the byte down, and on
 * zero re-arm it, step the pointer, and wrap the pointer
 * at a -1 entry (the $44A cell re-arms to $11 on the
 * $211F2 flavor and to $20 otherwise). */
static void dchain_count(uint32_t cnt, uint32_t ptr,
                         uint8_t rearm, uint32_t wrap, int pick)
{
    uint32_t p;

    *SIS_AT(cnt) = (uint8_t)(at_b(cnt) - 1u);
    if (at_b(cnt) != 0)
        return;
    *SIS_AT(cnt) = rearm;
    at_put32(ptr, at_u32(ptr) + 4u);
    p = at_u32(ptr);
    if ((int32_t)at_u32(p) != -1)
        return;
    if (pick && (int32_t)at_u32(p - 4u) == 0x211F2) {
        at_put32(ptr, 0x2121Eu);
        *SIS_AT(cnt) = 0x11u;
        return;
    }
    at_put32(ptr, wrap);
    if (pick)
        *SIS_AT(cnt) = 0x20u;
}

/* AND NOW THERE IS NO `mem` AT ALL. It was a forwarding handle for the
 * four sis_script calls below and nothing else - every other access
 * already went through the mem-free accessors in records.h or through
 * SIS_AT, because `mem[x]` with the NULL base a board passes is
 * arithmetic on a null pointer. The note here used to say it goes when
 * $12896 does, and $12896 has gone. */
void sis_13068(uint32_t slot, const struct sis_13068 *t)
{
    /* ONE CAST FOR THE WHOLE ROUTINE. It spelled this inline three
     * times for sis_pubreq, and sis_script now takes the record too,
     * so the seven call sites share one pointer. This routine still
     * takes the bare offset itself: its own field access goes through
     * the drv_/rec_ accessors, which is a separate conversion. */
    struct sis_drive_rec *drec = SIS_AS(struct sis_drive_rec, slot);
    int entry;
    int tail = 0;

    if (rec_status(slot) == 0)
        return;
    entry = (int)(int8_t)rec_mode(slot);
    if (drv_flavor(slot) == 3) {
        /* THE TRIO IS TWO ARRAYS ON TWO STRIDES, which is what naming
         * the cells made visible: a byte counter every TWO addresses
         * from sis_drive_counts and a long cursor every FOUR from
         * sis_drive_cursors. The six used to arrive as six context
         * fields spelled twice over, once here and once in the script
         * closure. */
        dchain_count(SIS_DRIVE_COUNTS_ADDR, SIS_DRIVE_CURSORS_ADDR,
                     2, 0x211FEu, 1);
        dchain_count(SIS_DRIVE_COUNTS_ADDR + 2u, SIS_DRIVE_CURSORS_ADDR + 4u,
                     3, 0x2126Eu, 0);
        dchain_count(SIS_DRIVE_COUNTS_ADDR + 4u, SIS_DRIVE_CURSORS_ADDR + 8u,
                     3, 0x212B2u, 0);
    }
    for (;;) {
        int mode = (int)(int8_t)rec_mode(slot);

        switch (mode) {
        case 0:
            if (drv_countdown(slot) != 0) {
                drv_set_countdown(slot, (uint16_t)(drv_countdown(slot) -
                                        1u));
                if (drv_countdown(slot) == 0 &&
                    rec_status(slot) == 1)
                    sis_script(drec, &t->scr);
            }
            tail = 1;
            break;
        case 1:
            if (drv_limit_a(slot) != 0)
                drv_set_count_a(slot, (uint8_t)(drv_count_a(slot) + 1u));
            if (drv_limit_a(slot) == drv_count_a(slot)) {
                uint32_t v0;
                uint32_t v4;

                drv_set_count_a(slot, 0);
                v0 = rec_vel_x(slot);
                rec_set_pos_x(slot, rec_pos_x(slot) + v0);
                v4 = rec_vel_y(slot);
                rec_set_pos_y(slot, rec_pos_y(slot) + v4);
                sis_pubreq(drec);
                if (sis_132e0(slot) != 0)
                    sis_script(drec, &t->scr);
            } else {
                tail = 1;
            }
            break;
        case 2:
            if (drv_limit_b(slot) != 0)
                drv_set_count_b(slot, (uint8_t)(drv_count_b(slot) + 1u));
            if (drv_limit_b(slot) == drv_count_b(slot)) {
                drv_set_count_b(slot, 0);
                if (drv_flavor(slot) == 6) {
                    drv_set_tick(slot, (uint8_t)(drv_tick(slot) + 1u));
                    if (drv_tick(slot) == 0x1E)
                        *SIS_AT(SIS_RAM_75E_ADDR) = 1;
                }
                if (drv_flavor(slot) == 0x19) {
                    uint32_t d = drv_frame_cur(slot) -
                                 drv_head(slot);
                    uint16_t w = (uint16_t)(d >> 3);
                    w = (uint16_t)((int32_t)(int16_t)w * 0x90);
                    at_put16(SIS_RAM_45C_ADDR, w);
                }
                sis_pubreq(drec);
                if (sis_132e0(slot) != 0)
                    sis_script(drec, &t->scr);
            } else {
                tail = 1;
            }
            break;
        case 3:
            drv_set_script_pc(slot, drv_script_src(slot));
            drv_set_head_alt(slot, 0x20C14u);
            drv_set_head(slot, 0x20C14u);
            drv_set_frame_cur(slot, 0x20C14u);
            sis_script(drec, &t->scr);
            break;
        case 4:
            drv_set_frame_cur(slot, 0x20C14u);
            tail = 1;
            break;
        default:
            break;
        }
        if (entry == (int)(int8_t)rec_mode(slot))
            break;
        if ((int)(int8_t)rec_mode(slot) != 1 ||
            drv_limit_a(slot) != 0)
            break;
        entry = (int)(int8_t)rec_mode(slot);
    }
    if (drv_flag1e(slot) == 1)
        return;
    if (tail != 0)
        sis_pubreq(drec);
}

/* Setup helper: state-2 plant scan, flagged word copy, and
 * the 25-entry drive walk. The scan loop exits on the count
 * like the ROM's BNE, and the drive walk always runs all 25.
 * Lands in .text.setup with the other setup leaves. */
SIS_PLACE(".text.setup")
/* NO `mem` AND NO CELLS. All six were map cells already or named in
 * this run: the level word, the slot base and count, the drive array
 * base, sis_ram_75e, and sis_reccount - which the overlap check is what
 * found, by refusing a second name for $40075C when one was proposed.
 * The closure holds only the four PORT STRUCTS now. */
void sis_12fd0(const struct sis_12fd0 *t)
{
    int k;

    if (at_u16(SIS_LEVEL_ADDR) == 2) {
        uint16_t n = at_u16(SIS_NSLOTS_ADDR);
        uint16_t i;

        for (i = 0; i != n; i++) {
            const struct sis_player_rec *s =
                (const struct sis_player_rec *)(const void *)SIS_AT(SIS_SLOTS_ADDR) + i;

            if (s->h.status == 1 && at_b(SIS_RAM_75E_ADDR) != 0 &&
                (s->h.spawn_attr == 10 || s->h.spawn_attr == 9)) {
                sis_plantrec(&t->plant);
                break;
            }
        }
    }
    if (at_b(SIS_RECCOUNT_ADDR) != 0)
        sis_wordcopy(&t->copy);
    for (k = 0; k < SIS_DRIVE_COUNT; k++) {
        if (t->drive != NULL)
            sis_13068(SIS_DRIVEREC_ADDR + (uint32_t)k * SIS_DRIVE_STRIDE,
                      t->drive);
        else
            ++t->declined->n;
    }
}

/* Foe placer: level-table straddle planting plus the
 * stale-record sweep. A spent free-slot scan ends planting
 * early; the BNE trip totals stay exact on both the free
 * scan and the sweep. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
void sis_foeplace(int p1, int p2, const struct sis_foeplace *t)
{
    uint16_t idx = at_u16(t->lvl_idx);
    uint32_t e = at_u32(t->lvl_tab + (uint32_t)idx * 4u);
    int8_t c1 = (int8_t)p1;
    int8_t c2 = (int8_t)p2;
    struct sis_foefree find;
    struct sis_foeheld held;
    unsigned int k;

    find.tab_addr = t->free_tab;
    held.base_addr = t->foe_base;
    while ((int8_t)at_b(e) != -1) {
        int32_t rec = sis_foefree(&find);

        if (rec == -1)
            break;
        held.rec_addr = e;
        if (sis_foeheld(&held) == 0) {
            int8_t b0 = (int8_t)at_b(e);
            int8_t b1 = (int8_t)at_b(e + 1u);

            if ((c2 == b0 || c2 == b1) && (c1 < b0 || b1 < c1)) {
                uint32_t s = (uint32_t)rec;
                uint32_t ptr = at_u32(e + SIS_SPAWN_AT(def));
                int8_t px = (int8_t)at_b(ptr + SIS_NODE_AT(x));
                int8_t py = (int8_t)at_b(ptr + SIS_NODE_AT(y));
                int32_t g;
                unsigned int j;

                at_put32(s + SIS_ACTOR_AT(way_head), ptr);
                at_put32(s + SIS_ACTOR_AT(way_cur), ptr);
                *SIS_AT(s + SIS_ACTOR_AT(h.spawn_attr)) =
                    at_b(e + SIS_SPAWN_AT(attr));
                at_put16(s + SIS_ACTOR_AT(span_lo), (uint16_t)(int16_t)b0);
                at_put16(s + SIS_ACTOR_AT(span_hi), (uint16_t)(int16_t)b1);
                /* The node's tile, centred in its cell. */
                at_put32(s + SIS_ACTOR_AT(h.pos_x), (uint32_t)((int32_t)px * 0x80000 + 0x40000));
                at_put32(s + SIS_ACTOR_AT(h.pos_y), (uint32_t)((int32_t)py * 0x80000 + 0x40000));
                sis_1bb08(&((const struct sis_actor_rec *)(const void *)(SIS_AT(s)))->h);
                g = sis_rground(1);
                at_put32(s + SIS_ACTOR_AT(h.ground), (uint32_t)g);
                at_put32(s + SIS_ACTOR_AT(h.vel_y), 0);
                at_put32(s + SIS_ACTOR_AT(h.vel_x), 0);
                *SIS_AT(s + SIS_ACTOR_AT(h.status)) = 1;
                /* MODE 0 ON EVERY PLANT, which is why no type 4
                 * record is ever BORN in mode 1 - see i19p. */
                *SIS_AT(s + SIS_ACTOR_AT(h.mode)) = 0;
                at_put32(s + SIS_ACTOR_AT(clear_28), 0);
                /* THROUGH THE ARRAY, not an offset plus a stride. The
                 * five six-byte entries at +$2C are the sight run, and
                 * $14D2E clears each one's LEADING WORD only - which
                 * `sight[j].value` says and `trail + j * 6` did not. */
                for (j = 0; j < 5u; j++)
                    at_put16(s + SIS_ACTOR_AT(sight[j].value), 0);
                at_put32(s + SIS_ACTOR_AT(seq_head), t->seq_addr);
                at_put32(s + SIS_ACTOR_AT(seq_cur), t->seq_addr);
                *SIS_AT(s + SIS_ACTOR_AT(step)) = 1;
                *SIS_AT(s + SIS_ACTOR_AT(counter)) = 0;
                *SIS_AT(s + SIS_ACTOR_AT(limit)) = 2;
                sis_150d0(s, t->pack);
                sis_spawnrec(4,
                             (int)(int8_t)at_b(s + SIS_ACTOR_AT(h.index)));
            }
        }
        e += SIS_SPAWN_STRIDE;
    }
    /* $14D8A: the span is a query key - sweep the live records and
     * clear the one the marble has walked away from. */
    for (k = 0; k < 4u; k++) {
        uint32_t s = t->foe_base + k * 0x60u;

        if (at_b(s + 0x18u) != 0) {
            int16_t w52 = (int16_t)at_u16(s + 0x52u);
            int16_t w54 = (int16_t)at_u16(s + 0x54u);
            int16_t q1 = (int16_t)c1;
            int16_t q2 = (int16_t)c2;

            if ((q1 == w52 && q2 < w52) || (q1 == w54 && w54 < q2)) {
                *SIS_AT(s + 0x18u) = 0;
                sis_unqueue(4, (int)(int8_t)at_b(s + 0x19u));
            }
        }
    }
}

static int8_t dchain_class(uint16_t w)
{
    return (int8_t)(int16_t)((int16_t)w >> 3);
}

/* One $150D0/$19E42 publish pack: copy the slot words
 * into the shared cells and fold the row, scroll, and
 * point average into the scroll long. */
/* THE SHARED PACK, and the three cells are gone from it. They were the
 * display pair and the height word yet again - the SIXTH and SEVENTH
 * routines to be handed them, counting through this one helper - so
 * dropping them here drops them from sis_150d0's context and
 * sis_19e42's at once. sis_1778e, sis_textpos, sis_199d6 and sis_18972
 * were the first four. */
static uint32_t dchain_pkpack(uint32_t slot, uint32_t dst)
{
    uint16_t gx = at_u16(slot + 0x0Cu);
    uint16_t gy = at_u16(slot + 0x10u);
    int16_t hi;
    int16_t avg;
    int16_t lo;
    uint32_t v;

    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x), gx);
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y), gy);
    hi = dchain_wrap((int)(int16_t)gy - (int)(int16_t)gx + 0x88);
    avg = (int16_t)(((int32_t)(int16_t)gx + (int32_t)(int16_t)gy) >> 1);
    lo = dchain_wrap((int)at_u16(slot + 0x14u) +
                     (int)at_u16(SIS_H97E_ADDR) + 0x54 - avg);
    v = ((uint32_t)(uint16_t)hi << 16) | (uint16_t)lo;
    at_put32(dst, v);
    return v;
}

void sis_150d0(uint32_t slot, const struct sis_150d0 *t)
{
    dchain_pkpack(slot, slot + 0x28u);
    sis_sight((struct sis_rec_head *)(void *)(SIS_AT(slot)), 2, NULL,
              t->sight);
}

/* SIS_T789_ADDR AND SIS_F0F_ADDR STOOD HERE and are in records.h now,
 * beside the strides and counts of the two arrays they are the bases
 * of. Both were first needed in this file; both are needed in slots.c
 * too, which had grown a second spelling of the first.
 *
 * Fold the record's velocity longs into its position longs. Typed, so
 * the walk below needs no base of its own: the two helpers were the
 * only reason it held one. */
static void walk_fold(struct sis_t789_rec *r)
{
    r->h.pos_x.all += r->h.vel_x.all;
    r->h.pos_y.all += r->h.vel_y.all;
}

/* Advance the +0x1C sequence pointer by one long and report
 * whether it landed on the $FFFFFFFF terminator. */
static int walk_step(struct sis_t789_rec *r)
{
    uint32_t s = rd_be32(r->seq_cur) + 4u;

    wr_be32(r->seq_cur, s);
    /* The sequence lives in ROM - $2197E to $21F8A across the three
     * kinds - so the terminator read is absolute, not through a base. */
    return at_u32(s) == 0xFFFFFFFFu;
}

/* NO `mem` AND NO CELLS. The level word, the player array and its count
 * are map constants, and the record base is the array records.h now
 * names - $401890, nine on a $28 stride, which is $10392's own
 * `clear(0x401890, 0x28, 9)`.
 *
 * THE GATE IS A LEVEL TEST, and naming it is the point: $400394 is the
 * level and this wants 4, so the whole routine runs on LEVEL 5 and
 * nowhere else. Attract never reaches it, which is why it had no board
 * coverage of any kind until a recorded game supplied one. */
/* -O2 EARNS ITS PLACE, measured against the ROM's 5735 cycles: 4863 at
 * the file's -Os and 3439 with it, so 0.85x becomes 0.59x. Nine records
 * with a three-way split each is enough body for it to work on.
 *
 * MEASURED AT ALL ONLY BY cycles_planted.rhai, which plants both calls
 * from one snapshot. This routine is gated on the level word holding 4,
 * so ab_cycles cannot reach it - it shipped with no figure, and the
 * first attempt at one read 0.03x by costing our gate check against
 * Atari's full walk. */
__attribute__((optimize("O2")))
void sis_1912c(void)
{
    struct sis_t789_rec *tab =
        (struct sis_t789_rec *)(void *)SIS_AT(SIS_T789_ADDR);
    uint8_t flag = 0;
    uint8_t i = 0;
    int k;

    if (at_u16(SIS_LEVEL_ADDR) != 4u)
        return;
    /* The scan counts in a BYTE against a WORD, as $15670's walk
     * does, so a count past 127 never matches. */
    while ((int16_t)(int8_t)i != (int16_t)at_u16(SIS_NSLOTS_ADDR)) {
        const struct sis_player_rec *p =
            (const struct sis_player_rec *)(const void *)SIS_AT(SIS_SLOTS_ADDR) + i;

        if (p->h.status == 1u && p->h.ground.w.whole == 0x3F6Eu
            && p->h.spawn_attr == 1u)
            flag = 1;
        i = (uint8_t)(i + 1u);
    }
    for (k = 0; k < SIS_T789_COUNT; k++) {
        struct sis_t789_rec *r = tab + k;
        int limit;

        if (r->h.status == 0u)
            continue;
        r->counter = (uint8_t)(r->counter + 1u);
        if (r->h.mode != 2u)
            r->h.mode = flag;
        limit = r->h.mode == 1u ? 1 : 3;
        if (limit <= (int)(int8_t)r->counter) {
            r->counter = 0;
            /* `kind != 7` IS A TYPE TEST. +$25 holds the record's own
             * type number - 7, 8 or 9, three records each, assigned by
             * sis_18ffa - so this arm is "types 8 and 9" and the two
             * below are type 7's. See records.h. */
            if (r->kind != 7u) {
                if (walk_step(r)) {
                    walk_fold(r);
                    sis_facing(r);
                }
            } else if (r->h.mode == 2u) {
                if (walk_step(r))
                    sis_facing(r);
            } else {
                walk_fold(r);
                r->h.spawn_attr = (uint8_t)(r->h.spawn_attr + 1u);
                if ((int8_t)r->h.spawn_attr >= 4) {
                    sis_facing(r);
                    r->h.spawn_attr = 0;
                }
            }
        }
        sis_199d6(r);
    }
}

/* TYPED ON THE TYPE $0F RECORD. The pack lands in that record's own
 * `order` at +$20, and the three words it clears are the first word of
 * each six-byte entry in the +$26 triple - which is what makes the
 * stride $38 with nothing spare.
 *
 * NO `mem`: sis_sight reads absolutely and so does the pack helper, so
 * the base had nowhere left to go. The three publish cells are gone
 * too: see dchain_pkpack. */
void sis_19e42(struct sis_f0f_rec *rec, const struct sis_19e42 *t)
{
    uint32_t slot = SIS_OFF(rec);
    int8_t cx = dchain_class((uint16_t)rec->h.pos_x.w.whole);
    int8_t cy = dchain_class((uint16_t)rec->h.pos_y.w.whole);

    dchain_pkpack(slot, slot + SIS_F0F_AT(order));
    if ((cx == 0x39 || cx == 0x31 || cx == 0x29) && cy >= 0x34) {
        /* THE PER-CALL RESET WENT WITH THE STRUCT. `st.cur = NULL;
         * st.parity = 0;` stood here and is what rom3.c's note called
         * the cause of this routine's divergence - our cursor
         * restarting where the ROM's carries across in RAM. It is not
         * the cause: both sides recompute the parity from `(l6 ^ r)`
         * before every use, so the carried value is read by neither.
         * See src/phys.c and oracle_effects.rhai's $19E42 note, which
         * counts the remaining byte rather than reasoning about it. */
        sis_sight(&rec->h, 3, rec, t->sight);
        return;
    }
    {
        unsigned int i;

        /* The first word of each triple, which the struct now says
         * outright: the ROM's `mulu.w #6` index at $19EEA is this
         * array's stride and nothing else. */
        for (i = 0; i < 3; i++)
            rec->sight[i].value = 0;
    }
}

void sis_19a40(const struct sis_19a40 *t)
{
    uint8_t pass;

    for (pass = 0; pass < 2; pass++) {
        uint8_t pair;

        for (pair = 0; pair < 5; pair++) {
            uint32_t tab = t->pairs + (uint32_t)pair * 2u;
            int8_t b0 = (int8_t)at_b(tab);
            int8_t b1 = (int8_t)at_b(tab + 1u);
            struct sis_f0f_rec *recs =
                (struct sis_f0f_rec *)(void *)SIS_AT(SIS_F0F_ADDR);
            struct sis_f0f_rec *r = recs;
            uint8_t d = 0;
            uint8_t n = 0;
            uint8_t local = 0;
            uint8_t k;

            for (k = 0; k < SIS_F0F_COUNT; k++) {
                if (r->h.status == 1u &&
                    (int16_t)b0 ==
                        (int16_t)((int16_t)r->h.pos_x.w.whole >> 3)) {
                    n++;
                    if (n < 2)
                        local = d;
                }
                r++;
                d++;
                if (d == 10)
                    break;
            }
            if (n > pass)
                continue;
            if (n != 1) {
                r = recs;
                d = 0;
                for (;;) {
                    if (r->h.status != 1u)
                        break;
                    r++;
                    d++;
                    if (d == 10)
                        break;
                }
                if (d == 10)
                    return;
            } else {
                uint32_t btab = at_u32(t->box + (uint32_t)local * 4u);
                int32_t dy =
                    (int32_t)b1 -
                    ((int32_t)(int16_t)at_u16(btab + 0x10u) >>
                     3);

                if (4 > dy)
                    continue;
                r = recs;
                d = 0;
                for (;;) {
                    if (r->h.status != 1u)
                        break;
                    r++;
                    d++;
                    if (d == 10)
                        break;
                }
                if (d == 10)
                    return;
            }
            /* THE PLANT WRITES EVERY FIELD, which is where this
             * record's layout came from: records.h cites these ten
             * stores. +$25 takes 8 as an initial LIMIT - $19BAA's walk
             * tests it against +$24 and rewrites it - and the type
             * handed to sis_spawnrec is the literal $0F. */
            r->h.status = 1u;
            r->h.mode = 1u;
            r->h.pos_x.all = ((uint32_t)(int32_t)b0 << 19) + 0x40000u;
            r->h.pos_y.all = ((uint32_t)(int32_t)b1 << 19) + 0x40000u;
            r->h.ground.all = 0x3FD80000u;
            r->counter = 0;
            r->h.spawn_attr = 0;
            r->limit = 8;
            wr_be32(r->seq_cur, 0x224CAu);
            r->h.vel_y.all = 0xFFFC0000u;
            sis_19e42(r, &t->e42);
            sis_spawnrec(0x0F, (int)(int8_t)r->h.index);
            sis_sound(t->dis, t->latch,
                      (uint8_t)at_u32(t->snd + (uint32_t)pair * 4u));
        }
    }
}

/* TYPED ON THE TYPE $0F RECORD, all ten of them. NO `mem`: sis_1bb08
 * takes a record, sis_unqueue and sis_19e42's pack read absolutely, and
 * what is left in the context is cells that are genuinely a caller's.
 *
 * THE LEVEL GATE IS THE SAME SHAPE AS $1912C's: $19BB0 wants the level
 * word to hold 4, so this whole worker runs on LEVEL 5 and nowhere
 * else, and attract never enters it. */
void sis_19baa(const struct sis_19baa *t)
{
    struct sis_f0f_rec *tab =
        (struct sis_f0f_rec *)(void *)SIS_AT(SIS_F0F_ADDR);
    uint8_t k;

    if (at_u16(t->lvl) != 4)
        return;
    if (at_b(t->gate762) != 0 && (at_u32(t->lo10) & 7u) == 0)
        sis_19a40(&t->a40);
    for (k = 0; k < SIS_F0F_COUNT; k++) {
        struct sis_f0f_rec *r = tab + k;

        if (r->h.status != 0u) {
            int bVar3 = 0;

            r->counter++;
            if (r->limit <= r->counter) {
                uint32_t link;

                r->counter = 0;
                link = rd_be32(r->seq_cur) + 4u;
                wr_be32(r->seq_cur, link);
                if ((int32_t)at_u32(link) == -1 && r->h.mode != 2u) {
                    int found = 1;
                    uint8_t j;

                    for (j = 0; j < SIS_F0F_COUNT; j++) {
                        const struct sis_f0f_rec *q = tab + j;

                        if (q != r && q->h.status == 1u &&
                            (int16_t)q->h.pos_x.w.whole ==
                                (int16_t)r->h.pos_x.w.whole &&
                            (int16_t)q->h.pos_y.w.whole <
                                (int16_t)r->h.pos_y.w.whole) {
                            found = 0;
                            break;
                        }
                    }
                    wr_be32(r->seq_cur, 0x224D6u);
                    r->h.mode = 0;
                    if (r->h.spawn_attr != 0)
                        r->h.spawn_attr--;
                    if (r->h.spawn_attr == 0) {
                        if ((int32_t)r->h.vel_y.all == -0x20000 &&
                            found) {
                            uint16_t st =
                                at_u16(t->randcell);

                            r->limit = 1;
                            r->h.vel_y.all = 0xFFFC0000u;
                            r->h.spawn_attr =
                                (uint8_t)(sis_rand(&st, 2u) + 4u);
                            at_put16(t->randcell, st);
                        } else {
                            uint16_t st =
                                at_u16(t->randcell);

                            r->limit = 4;
                            r->h.vel_y.all = 0xFFFE0000u;
                            r->h.spawn_attr =
                                (uint8_t)(sis_rand(&st, 2u) + 1u);
                            at_put16(t->randcell, st);
                        }
                    }
                } else if ((int32_t)at_u32(link) == -1 &&
                           r->h.mode == 2u) {
                    r->h.status = 0;
                    sis_unqueue(0x0F, (int)(int8_t)r->h.index);
                }
            }
            if (r->h.mode == 0u) {
                uint32_t y = r->h.pos_y.all;
                int32_t g;

                r->h.pos_y.all = r->h.vel_y.all + y;
                sis_1bb08(&r->h);
                g = sis_rground(1);
                if ((int32_t)r->h.ground.all < g) {
                    r->h.pos_y.all = y & 0xFFFC0000u;
                    wr_be32(r->seq_cur, 0x224E2u);
                    r->counter = 0;
                    r->limit = 1;
                    r->h.mode = 2;
                    bVar3 = 1;
                }
            }
            sis_19e42(r, &t->e42);
            /* +$22 IS `order`'s LOW WORD, not a cell of its own - the
             * same read $1844A makes on a row record's +$0E, and for
             * the same reason: the decision is made on the packed
             * scroll low word sis_19e42 has just written. */
            if (bVar3 && ((int16_t)r->h.pos_x.w.whole >> 3) < 0x35 &&
                -1 < (int16_t)rd_be16(r->order + 2) &&
                (int16_t)rd_be16(r->order + 2) < 0xF0) {
                /* $158AC rings the sound hardware; no work-RAM
                 * effect to port. */
            }
        }
    }
}

/* Publish pack: write the record point through the
 * shared cells, then pack the scroll long from the
 * word difference and the averaged point. Lands in
 * .text with the other display-chain ports. */
/* TYPED, AND BOTH CALLERS ARE THE SAME ARRAY: this walk and sis_18ffa's
 * seeder both run over the nine type 7/8/9 records, so there was never
 * a second record shape for it to serve. +$20 is `order`, the hi<<16|lo
 * pack sis_1778e and sis_textpos build at their own records' offsets.
 *
 * NO CONTEXT AT ALL, and the three cells it held are why: {B_G690,
 * B_G692, B_H97E} is the display pair and the height word, the SAME
 * three sis_1778e carried until they were shown to be board facts in
 * two spellings rather than a caller's choice. This is the third
 * routine that publishes that pair; all three reach it absolutely now. */
void sis_199d6(struct sis_t789_rec *rec)
{
    uint16_t gx = (uint16_t)rec->h.pos_x.w.whole;
    uint16_t gy = (uint16_t)rec->h.pos_y.w.whole;
    uint16_t hi = (uint16_t)((uint16_t)(gy - gx) + 0x88u);
    int16_t lo = dchain_wrap((int)(int16_t)rec->h.ground.w.whole +
                             (int)(int16_t)at_u16(SIS_H97E_ADDR) + 0x54);
    int32_t avg =
        ((int32_t)(int16_t)gy + (int32_t)(int16_t)gx) >> 1;

    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x), gx);
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y), gy);
    lo = dchain_wrap((int)lo - (int)(int16_t)avg);
    wr_be32(rec->order, ((uint32_t)hi << 16) | (uint16_t)lo);
}

/* Level-4 record seeder: early out when any of the nine
 * records is live, else plant kinds 7/8/9 by thirds with
 * collide-checked random positions, then face, publish,
 * and spawn each record. The +0x19 id passes through to
 * the spawn slot untouched. Lands in .text.setup with
 * the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_18ffa(const struct sis_18ffa *t)
{
    uint8_t k;
    uint32_t r;

    for (k = 0, r = t->rec; k < 9; k++, r += 0x28u) {
        if (at_b(r + 0x18u) == 1)
            return;
    }
    for (k = 0, r = t->rec; k < 9; k++, r += 0x28u) {
        uint16_t st = at_u16(t->randcell);

        *SIS_AT(r + 0x25u) = k < 3 ? (uint8_t)7 : (k < 6 ? (uint8_t)8 : (uint8_t)9);
        *SIS_AT(r + 0x18u) = 1;
        *SIS_AT(r + 0x1Au) = 0;
        for (;;) {
            uint16_t rx;
            uint16_t ry;

            rx = sis_rand(&st, 0x20u);
            rx = (uint16_t)((uint32_t)rx * 4u + 0x2CAu);
            ry = sis_rand(&st, 0x20u);
            ry = (uint16_t)((uint32_t)ry * 4u + 0x2D2u);
            at_put32(r + 0x0Cu, (uint32_t)rx << 16);
            at_put32(r + 0x10u, (uint32_t)ry << 16);
            if (sis_collide((const struct sis_t789_rec *)(const void *)(SIS_AT(r))) == 0)
                break;
        }
        at_put16(t->randcell, st);
        at_put32(r + 0x14u, 0x3F6E0000u);
        at_put32(r + 0x08u, 0);
        at_put32(r + 0x04u, 0);
        at_put32(r, 0);
        *SIS_AT(r + 0x1Bu) = 0;
        sis_facing((struct sis_t789_rec *)(void *)(SIS_AT(r)));
        sis_199d6((struct sis_t789_rec *)(void *)(SIS_AT(r)));
        sis_spawnrec((int)(int8_t)at_b(r + 0x25u),
                     (int)(int8_t)at_b(r + 0x19u));
    }
}

/* Transition dispatcher: derive the class pair from the
 * two shorts and the holder word, then run the entry
 * arms and the level-gated arms. The compares are
 * signed bytes, matching the ROM cmpi.b branches; the
 * shift is arithmetic, matching asr.l. Lands in
 * .text.setup with the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_144e4(int p1, int p2,
               const struct sis_144e4 *t)
{
    int16_t w = (int16_t)at_u16(at_u32(t->ptr474) + 0x10u);
    int8_t c1 = (int8_t)(((p1 - (int)w) >> 4) & 0xFF);
    int8_t c2 = (int8_t)(((p2 - (int)w) >> 4) & 0xFF);

    if (c1 == c2)
        return;
    {
        uint16_t lvl;

        /* THE PAIR COMPUTED ABOVE NOW REACHES IT. It used to ride in
         * the context, where nothing assigned it, so this routine
         * ran on whatever the wiring held - never caught because
         * board_rsp.c declines the whole $144E4. */
        sis_marbplace((int)c1, (int)c2, &t->marb);
        sis_foeplace((int)c1, (int)c2, &t->foe);
        sis_17346((int)c1, (int)c2, &t->acid);
        sis_transplant_from((int)c1, (int)c2, t->levels, t->subs);
        lvl = at_u16(t->lvl);
        if (lvl == 3) {
            if (c1 < 0x29 && 0x28 < c2)
                sis_qpush(t->qpush_qc, t->qpush_cap, 9);
            if (0x28 < c1 && c2 < 0x29)
                sis_qpush(t->qpush_qc, t->qpush_cap, 8);
        }
        if (lvl == 4) {
            if ((c1 < 0x1D || 0x38 < c1) && 0x1C < c2 && c2 < 0x39)
                sis_18ffa(&t->seed);
            if (0x1C < c1 && c1 < 0x39 && (c2 < 0x1D || 0x38 < c2)) {
                /* No copy: sis_recclr takes a const pointer now, so
                 * the sub-context goes straight through. The copy was
                 * only here to drop const and it cost a memcpy. */
                sis_recclr(&t->clear);
            }
            if ((c1 < 0x03 || 0x1B < c1) && 0x02 < c2 && c2 < 0x1C)
                *SIS_AT(t->flag762) = 1;
            if (0x02 < c1 && c1 < 0x1C && (c2 < 0x03 || 0x1B < c2))
                *SIS_AT(t->flag762) = 0;
        }
    }
}

/* One planted acid record: position from the table
 * long, publish, ground, mover, packer, spawn. Lives in
 * .text.setup with its caller: the default .text home
 * would overflow chunk F into chunk G. */
SIS_PLACE(".text.setup")
static void plant17346(uint32_t el, uint32_t rec, uint32_t ptr)
{
    int8_t px = (int8_t)at_b(ptr);
    int8_t py = (int8_t)at_b(ptr + 1u);
    /* THE SECOND FIELDWISE COPY TO GO. It read "FIELDWISE AND NOT A
     * COPY: a struct assignment compiles to memcpy, which the
     * freestanding ROM3 link does not carry" - true, and beside the
     * point once the struct being copied stopped existing. */

    at_put32(rec + SIS_ACID_AT(def_cur), ptr);
    at_put32(rec + SIS_ACID_AT(def_base), ptr);
    *SIS_AT(rec + SIS_ACID_AT(h.spawn_attr)) = at_b(el + SIS_SPAWN_AT(attr));
    at_put16(rec + SIS_ACID_AT(span_lo), (uint16_t)(int8_t)at_b(el + SIS_SPAWN_AT(lo)));
    at_put16(rec + SIS_ACID_AT(span_hi), (uint16_t)(int8_t)at_b(el + SIS_SPAWN_AT(hi)));
    /* NO $40000: the marble and Muncher spawners add it to centre
     * the object in its cell, this one does not. */
    at_put32(rec + SIS_ACID_AT(h.pos_x), (uint32_t)(int32_t)px << 19);
    at_put32(rec + SIS_ACID_AT(h.pos_y), (uint32_t)(int32_t)py << 19);
    sis_1bb08(&((const struct sis_acid_rec *)(const void *)(SIS_AT(rec)))->h);
    at_put32(rec + SIS_ACID_AT(h.ground), (uint32_t)sis_rground(1));
    at_put32(rec + SIS_ACID_AT(h.vel_y), 0);
    at_put32(rec, 0);
    *SIS_AT(rec + SIS_ACID_AT(h.status)) = 1;
    *SIS_AT(rec + SIS_ACID_AT(h.mode)) = 0;
    at_put32(rec + SIS_ACID_AT(clear_28), 0);
    sis_acidmove((struct sis_acid_rec *)(void *)SIS_AT(rec));
    sis_1778e((struct sis_rec_head *)(void *)SIS_AT(rec));
    sis_spawnrec(0x0E, (int)(int8_t)at_b(rec + SIS_ACID_AT(h.index)));
}

/* Acid transition spawner: level-table walk, random or
 * fixed planting per entry, then the stale-holder sweep.
 * A refused free slot abandons planting for the sweep,
 * exactly like the ROM goto. Lands in .text.setup with
 * the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_17346(int c1, int c2,
               const struct sis_17346 *t)
{
    int8_t b1 = (int8_t)c1;
    int8_t b2 = (int8_t)c2;
    uint32_t el = at_u32(t->lvl_tab + (uint32_t)at_u16(t->lvl_idx) * 4u);

entry:
    if ((int8_t)at_b(el) == -1)
        goto sweep;
    {
        struct sis_acidheld held = {el, t->rec};

        if (sis_acidheld(&held) == 0 &&
            (b2 == (int8_t)at_b(el + SIS_SPAWN_AT(lo)) ||
             b2 == (int8_t)at_b(el + SIS_SPAWN_AT(hi))) &&
            (b1 < (int8_t)at_b(el + SIS_SPAWN_AT(lo)) ||
             (int8_t)at_b(el + SIS_SPAWN_AT(hi)) < b1)) {
            /* A ZERO def TAKES THE RANDOM PATH, which is level 3;
             * level 6's entries name their own. */
            if (at_u32(el + SIS_SPAWN_AT(def)) == 0) {
                uint16_t st = at_u16(t->randcell);
                uint16_t r = sis_rand(&st, 2u);
                uint32_t tab;
                uint8_t n;
                uint8_t j;

                at_put16(t->randcell, st);
                /* THE COIN FLIP picks one of four windows into the
                 * pointer array at $23D62, and the attr picks the
                 * WAVE SIZE: one pool on $05, six on anything else. */
                if (r == 0)
                    tab = (int8_t)at_b(el + SIS_SPAWN_AT(attr)) == 5 ?
                          t->t62 : t->t6a;
                else
                    tab = (int8_t)at_b(el + SIS_SPAWN_AT(attr)) == 5 ?
                          t->t66 : t->t82;
                n = (int8_t)at_b(el + SIS_SPAWN_AT(attr)) == 5 ? 1 : 6;
                for (j = 0; j < n; j++) {
                    struct sis_acidfree fr = {t->rec};
                    int32_t rec = sis_acidfree(&fr);

                    if (rec < 0)
                        goto sweep;
                    plant17346(el, (uint32_t)rec,
                               at_u32(tab + (uint32_t)j * 4u));
                }
            } else {
                struct sis_acidfree fr = {t->rec};
                int32_t rec = sis_acidfree(&fr);

                if (rec < 0)
                    goto sweep;
                plant17346(el, (uint32_t)rec,
                           at_u32(el + SIS_SPAWN_AT(def)));
            }
        }
    }
    el += SIS_SPAWN_STRIDE;
    goto entry;
sweep:
    {
        uint8_t k;

        for (k = 0; k < SIS_ACID_COUNT; k++) {
            uint32_t r = t->rec + (uint32_t)k * SIS_ACID_STRIDE;
            int16_t w34 = (int16_t)at_u16(r + SIS_ACID_AT(span_lo));
            int16_t w36 = (int16_t)at_u16(r + SIS_ACID_AT(span_hi));

            if (at_b(r + SIS_ACID_AT(h.status)) != 0 &&
                (((int16_t)b1 == w34 && (int16_t)b2 < w34) ||
                 ((int16_t)b1 == w36 && w36 < (int16_t)b2))) {
                *SIS_AT(r + 0x18u) = 0;
                sis_unqueue(0x0E, (int)(int8_t)at_b(r + 0x19u));
            }
        }
    }
}
