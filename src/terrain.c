/* The terrain chain behind $16EC6. */
#include "terrain.h"

static uint16_t rd_w(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void wr_w(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static void wr_l(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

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
