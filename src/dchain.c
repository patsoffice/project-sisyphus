#include "dchain.h"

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
