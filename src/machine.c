/* Setup-machine leaves: the clears and resets $11452 runs on its
 * way into a round. */
#include "machine.h"

#include "frame.h"

static void wr_l(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

static uint16_t rd_w(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void wr_w(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

void sis_12174(uint8_t *mem, uint32_t base)
{
    unsigned int i;

    /* $1217A counts 2047 down through a dbf, so 2048 longs. */
    for (i = 0; i < 2048u; i++)
        wr_l(mem, base + i * 4u, 0);
}

void sis_17044(uint8_t *mem, uint32_t src, uint32_t dst)
{
    unsigned int row;
    unsigned int k;

    for (row = 0; row < 6u; row++) {
        for (k = 0; k < 20u; k++)
            wr_w(mem, dst + k * 2u, rd_w(mem, src + k * 2u));
        src += 20u * 2u;
        /* $28 moved by the copy plus the $58 added after it. */
        dst += 20u * 2u + 0x58u;
    }
}

void sis_28c7e(uint8_t *mem, uint32_t base, int16_t row)
{
    /* $28C84 shifts the row left six as a WORD, and $28C9C tests
     * for inequality rather than for passing the end. */
    int16_t i = (int16_t)((uint16_t)row << 6);

    while (i != 1920) {
        bios_tpoke(mem, base, i, 0);
        ++i;
    }
}

void sis_28580(uint8_t *mem, const struct sis_28580 *t)
{
    unsigned int i;

    bios_vinit(mem, &t->v);
    for (i = 0; i < 4u; i++)
        wr_l(mem, t->cells[i], t->strings[i]);
}

void sis_28ca6(const struct sis_28ca6 *t)
{
    uint8_t *mem = t->mem;
    unsigned int i;

    /* $28CD2 compares 31 against the counter, so 31 records. */
    for (i = 0; i < 31u; i++) {
        uint32_t rec = t->recs + i * 14u;

        mem[rec] = 0;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
        /* Records are even-aligned in work RAM, so this stays
         * aligned - the same cast sis_build's own pre-pass makes. */
        sis_extents((struct sis_extent_head *)(mem + rec), t->ext);
#pragma GCC diagnostic pop
        mem[t->queue + i] = 0xFF;
    }
    /* $28CD6 and $28CE2: the counter goes up before each build,
     * which is what $28DEA would otherwise have done. */
    mem[t->f3f0] = (uint8_t)(mem[t->f3f0] + 1u);
    (void)sis_build(t->build, t->list, t->opt_ae, 1, t->ext, t->pages,
                    t->count);
    mem[t->f3f0] = (uint8_t)(mem[t->f3f0] + 1u);
    (void)sis_build(t->build, t->list, t->opt_ae, 1, t->ext, t->pages,
                    t->count);
    mem[t->f39a] = 1;
    sis_frame_wait(t->tick, t->counter);
}

void sis_11428(const struct sis_11428 *t)
{
    sis_frame_wait(t->tick, t->counter);
    sis_palclear(t->pal);
    sis_12174(t->mem, t->play);
    sis_28580(t->mem, t->desc);
    /* $11440 pushes a zero long, so the blank starts at row 0. */
    sis_28c7e(t->mem, t->text, 0);
    sis_28ca6(t->olist);
}
