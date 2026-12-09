#include "dchain.h"

#include "slots.h"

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
