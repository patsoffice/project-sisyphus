#include "dchain.h"

#include "script.h"
#include "slots.h"

/* Wrap a computed value to a signed word, matching the
 * 68010 word arithmetic exactly. */
static int16_t dchain_wrap(int v)
{
    return (int16_t)(uint16_t)v;
}

static uint16_t dchain_u16(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void dchain_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static uint32_t dchain_u32(const uint8_t *mem, uint32_t off)
{
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
           ((uint32_t)mem[off + 2u] << 8) | mem[off + 3u];
}

static void dchain_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

void sis_1bb08(uint8_t *mem, uint32_t slot,
               const struct sis_1bb08 *t)
{
    dchain_put16(mem, t->g690, dchain_u16(mem, slot + 0x0Cu));
    dchain_put16(mem, t->g692, dchain_u16(mem, slot + 0x10u));
    sis_pubsplit(mem, t->disp);
}

void sis_1bbaa(uint8_t *mem, const struct sis_1bbaa *t)
{
    uint32_t state = (uint32_t)dchain_u16(mem, t->state);
    uint32_t head;
    int n;
    int i;
    int fired = 0;

    if (mem[t->flag] == 0)
        return;
    /* Unsigned gate: the ROM branches away on lower-or-same. */
    if (mem[t->thresh + state] <= mem[t->cmp])
        return;
    head = dchain_u32(mem, t->classes + state * 4u);
    if (mem[head] == 0xFFu)
        return;
    /* The ROM walks a wrapping byte counter against the count
     * word, so counts past a byte wrap hang it the way the
     * $15BD0 count does; the port iterates the count and
     * terminates instead. */
    n = (int)(int16_t)dchain_u16(mem, t->count);
    for (i = 0; i < n; i++) {
        uint32_t s = t->base + (uint32_t)i * 0xE2u;
        uint32_t q;

        if (mem[s + 0x18u] != 1 || mem[s + 0x1Au] != 0)
            continue;
        if (!((int16_t)dchain_u16(mem, s + 0x6Au) > 2 &&
              (int16_t)dchain_u16(mem, s + 0x6Au) < 7))
            continue;
        q = head;
        while (mem[q] != 0xFFu) {
            if (mem[q] == mem[s + 0x1Bu]) {
                fired = 1;
                break;
            }
            q++;
        }
    }
    if (!fired)
        return;
    mem[t->flag] = 0;
    for (i = 0; i < n; i++) {
        uint32_t s = t->base + (uint32_t)i * 0xE2u;

        if (mem[s + 0x18u] == 1)
            mem[s + 0xCBu] = 1;
    }
}

/* One $17934 candidate publish: expand the entry bytes
 * into the shared words, quantize, and fold the rebuilt
 * ground into the scroll metric. */
static int16_t gprox_fold(uint8_t *mem, uint32_t a3,
                          const struct sis_17934 *t)
{
    const struct sis_respawn *r = &t->rsp;
    uint16_t gx = (uint16_t)((uint16_t)mem[a3] * 8u + 4u);
    uint16_t gy = (uint16_t)((uint16_t)mem[a3 + 1u] * 8u + 4u);
    int16_t avg;
    int32_t ground;
    int16_t ghi;
    int16_t s;

    dchain_put16(mem, r->g690, gx);
    dchain_put16(mem, r->g692, gy);
    sis_pubsplit(mem, t->disp);
    ground = sis_rground(mem, 1, r);
    ghi = (int16_t)(ground >> 16);
    avg = (int16_t)(((int32_t)(int16_t)gx + (int32_t)(int16_t)gy) >> 1);
    s = dchain_wrap((int)ghi + (int)dchain_u16(mem, r->h97e));
    s = dchain_wrap((int)s + 0x54);
    return dchain_wrap((int)s - (int)avg);
}

void sis_17934(uint8_t *mem, uint32_t slot,
               const struct sis_17934 *t)
{
    const struct sis_respawn *r = &t->rsp;
    int idx = 1 - (int)(int8_t)mem[slot + 0x19u];
    uint32_t rec = dchain_u32(mem, t->eff6 + (uint32_t)((int32_t)idx * 4));
    int16_t state = (int16_t)dchain_u16(mem, r->state);
    int cls = (int)(int8_t)mem[rec + 0x1Bu];
    int16_t upper = (int16_t)dchain_u16(mem, rec + 0x20u);
    int16_t lower;
    uint32_t head;
    uint32_t a3;
    int16_t s;
    int found = 0;

    if (upper > (int16_t)dchain_u16(mem, t->hi))
        upper = (int16_t)dchain_u16(mem, t->hi);
    else if (upper < (int16_t)dchain_u16(mem, t->lo))
        upper = (int16_t)dchain_u16(mem, t->lo);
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
    if (mem[slot + 0x19u] != 0)
        head = dchain_u32(mem, t->d92 + (uint32_t)state * 4u);
    else
        head = dchain_u32(mem, t->d62 + (uint32_t)state * 4u);
    a3 = head;
    while (mem[a3] != 0xFFu) {
        if (mem[a3] == mem[rec + 0x1Bu]) {
            found = 1;
            break;
        }
        a3++;
    }
    dchain_put32(mem, r->g462, 0);
    dchain_put32(mem, r->g466, 0);
    mem[r->g472] = 0xFFu;
    if (found) {
        a3 = dchain_u32(mem, t->e1a + (uint32_t)state * 4u);
        while (mem[a3] != 0xFFu) {
            if (mem[a3 + 2u] == mem[rec + 0x1Bu]) {
                uint16_t gx = (uint16_t)((uint16_t)mem[a3] * 8u + 4u);
                uint16_t gy =
                    (uint16_t)((uint16_t)mem[a3 + 1u] * 8u + 4u);

                s = gprox_fold(mem, a3, t);
                if (sis_rprox(mem, slot, (int)gx, (int)gy, 0x180, r) == 0 &&
                    s < upper && lower < s) {
                    dchain_put32(mem, r->g462, (uint32_t)(int32_t)(int16_t)gx);
                    dchain_put32(mem, r->g466, (uint32_t)(int32_t)(int16_t)gy);
                    mem[r->g472] = mem[a3 + 2u];
                    upper = s;
                }
            }
            a3 += 4u;
        }
    }
    if (mem[r->g472] == 0xFFu) {
        uint16_t la = 0;
        uint16_t l10 = 0;
        uint8_t cl = 0;
        uint32_t q;

        a3 = dchain_u32(mem, t->e1a + (uint32_t)state * 4u);
        while (mem[a3] != 0xFFu) {
            int hit = 0;

            q = head;
            while (mem[q] != 0xFFu) {
                if (mem[a3 + 2u] == mem[q]) {
                    hit = 1;
                    break;
                }
                q++;
            }
            {
                uint16_t gx = (uint16_t)((uint16_t)mem[a3] * 8u + 4u);
                uint16_t gy =
                    (uint16_t)((uint16_t)mem[a3 + 1u] * 8u + 4u);

                s = gprox_fold(mem, a3, t);
                if (la == 0 && s < 0xE8 && 8 < s) {
                    la = gx;
                    l10 = gy;
                    cl = mem[a3 + 2u];
                }
                if (sis_rprox(mem, slot, (int)gx, (int)gy, 0x180, r) == 0 &&
                    s < upper && lower < s && hit) {
                    dchain_put32(mem, r->g462, (uint32_t)(int32_t)(int16_t)gx);
                    dchain_put32(mem, r->g466, (uint32_t)(int32_t)(int16_t)gy);
                    mem[r->g472] = mem[a3 + 2u];
                    upper = s;
                }
            }
            a3 += 4u;
        }
        if (dchain_u32(mem, r->g462) == 0) {
            dchain_put32(mem, r->g462, (uint32_t)(int32_t)(int16_t)la);
            dchain_put32(mem, r->g466, (uint32_t)(int32_t)(int16_t)l10);
            mem[r->g472] = cl;
        }
    }
}

int sis_132e0(uint8_t *mem, uint32_t slot)
{
    uint32_t cur;
    int hit = 0;

    cur = dchain_u32(mem, slot + 0x3Eu) + 4u;
    if (mem[slot + 0x1Eu] != 0)
        cur += 4u;
    dchain_put32(mem, slot + 0x3Eu, cur);
    if ((int32_t)dchain_u32(mem, cur) == -1) {
        hit = 1;
        if (mem[slot + 0x1Au] == 2)
            dchain_put32(mem, slot + 0x3Eu,
                         dchain_u32(mem, slot + 0x46u));
        else
            dchain_put32(mem, slot + 0x3Eu,
                         dchain_u32(mem, slot + 0x4Au));
        if (dchain_u16(mem, slot + 0x1Cu) == 0) {
            hit = 0;
        } else {
            dchain_put16(mem, slot + 0x1Cu,
                         (uint16_t)(dchain_u16(mem, slot + 0x1Cu) - 1u));
            if (dchain_u16(mem, slot + 0x1Cu) != 0)
                hit = 0;
        }
    }
    return hit;
}

/* One $13068 countdown cell: tick the byte down, and on
 * zero re-arm it, step the pointer, and wrap the pointer
 * at a -1 entry (the $44A cell re-arms to $11 on the
 * $211F2 flavor and to $20 otherwise). */
static void dchain_count(uint8_t *mem, uint32_t cnt, uint32_t ptr,
                         uint8_t rearm, uint32_t wrap, int pick)
{
    uint32_t p;

    mem[cnt]--;
    if (mem[cnt] != 0)
        return;
    mem[cnt] = rearm;
    dchain_put32(mem, ptr, dchain_u32(mem, ptr) + 4u);
    p = dchain_u32(mem, ptr);
    if ((int32_t)dchain_u32(mem, p) != -1)
        return;
    if (pick && (int32_t)dchain_u32(mem, p - 4u) == 0x211F2) {
        dchain_put32(mem, ptr, 0x2121Eu);
        mem[cnt] = 0x11u;
        return;
    }
    dchain_put32(mem, ptr, wrap);
    if (pick)
        mem[cnt] = 0x20u;
}

void sis_13068(uint8_t *mem, uint32_t slot,
               const struct sis_13068 *t)
{
    int entry;
    int tail = 0;

    if (mem[slot + 0x18u] == 0)
        return;
    entry = (int)(int8_t)mem[slot + 0x1Au];
    if (mem[slot + 0x1Fu] == 3) {
        dchain_count(mem, t->c456, t->p44a, 2, 0x211FEu, 1);
        dchain_count(mem, t->c458, t->p44e, 3, 0x2126Eu, 0);
        dchain_count(mem, t->c45a, t->p452, 3, 0x212B2u, 0);
    }
    for (;;) {
        int mode = (int)(int8_t)mem[slot + 0x1Au];

        switch (mode) {
        case 0:
            if (dchain_u16(mem, slot + 0x1Cu) != 0) {
                dchain_put16(mem, slot + 0x1Cu,
                             (uint16_t)(dchain_u16(mem, slot + 0x1Cu) -
                                        1u));
                if (dchain_u16(mem, slot + 0x1Cu) == 0 &&
                    mem[slot + 0x18u] == 1)
                    sis_script(mem, slot, &t->scr);
            }
            tail = 1;
            break;
        case 1:
            if (mem[slot + 0x21u] != 0)
                mem[slot + 0x20u]++;
            if (mem[slot + 0x21u] == mem[slot + 0x20u]) {
                uint32_t v0;
                uint32_t v4;

                mem[slot + 0x20u] = 0;
                v0 = dchain_u32(mem, slot);
                dchain_put32(mem, slot + 0x0Cu,
                             dchain_u32(mem, slot + 0x0Cu) + v0);
                v4 = dchain_u32(mem, slot + 4u);
                dchain_put32(mem, slot + 0x10u,
                             dchain_u32(mem, slot + 0x10u) + v4);
                sis_pubreq(mem, slot, &t->pub);
                if (sis_132e0(mem, slot) != 0)
                    sis_script(mem, slot, &t->scr);
            } else {
                tail = 1;
            }
            break;
        case 2:
            if (mem[slot + 0x23u] != 0)
                mem[slot + 0x22u]++;
            if (mem[slot + 0x23u] == mem[slot + 0x22u]) {
                uint16_t w;

                mem[slot + 0x22u] = 0;
                if (mem[slot + 0x1Fu] == 6) {
                    mem[slot + 0x25u]++;
                    if (mem[slot + 0x25u] == 0x1E)
                        mem[t->f75e] = 1;
                }
                if (mem[slot + 0x1Fu] == 0x19) {
                    uint32_t d = dchain_u32(mem, slot + 0x3Eu) -
                                 dchain_u32(mem, slot + 0x46u);

                    w = (uint16_t)(d >> 3);
                    w = (uint16_t)((int32_t)(int16_t)w * 0x90);
                    dchain_put16(mem, t->w45c, w);
                }
                sis_pubreq(mem, slot, &t->pub);
                if (sis_132e0(mem, slot) != 0)
                    sis_script(mem, slot, &t->scr);
            } else {
                tail = 1;
            }
            break;
        case 3:
            dchain_put32(mem, slot + 0x36u,
                         dchain_u32(mem, slot + 0x3Au));
            dchain_put32(mem, slot + 0x4Au, 0x20C14u);
            dchain_put32(mem, slot + 0x46u, 0x20C14u);
            dchain_put32(mem, slot + 0x3Eu, 0x20C14u);
            sis_script(mem, slot, &t->scr);
            break;
        case 4:
            dchain_put32(mem, slot + 0x3Eu, 0x20C14u);
            tail = 1;
            break;
        default:
            break;
        }
        if (entry == (int)(int8_t)mem[slot + 0x1Au])
            break;
        if ((int)(int8_t)mem[slot + 0x1Au] != 1 ||
            mem[slot + 0x21u] != 0)
            break;
        entry = (int)(int8_t)mem[slot + 0x1Au];
    }
    if (mem[slot + 0x1Eu] == 1)
        return;
    if (tail != 0)
        sis_pubreq(mem, slot, &t->pub);
}
