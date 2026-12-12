/* Cartridge boot helpers: the entry init and the attract poller. */
#include "boot.h"

#include "membus.h"

void sis_100e0(uint8_t *mem, const struct sis_boot *b,
               struct bios_vmode *stage)
{
    uint16_t opt = rd_w(mem, b->opt);

    /* $100E0 pushes a zero and then the option word, so $4D98 sees
     * the option at sp+6 and the zero at sp+10. */
    bios_vmode(mem, &b->slice, stage, opt, 0);

    wr_w(mem, b->tick, (uint16_t)(rd_w(mem, b->tick) + 1u));
    mem[b->flag] = 0;
    wr_w(mem, b->timer, 300);
}

void sis_10146(uint8_t *mem, const struct sis_boot *b)
{
    int32_t ev = bios_popev(mem, &b->slice);

    /* $1014C compares the whole long, which only the empty answer
     * matches: a popped byte leaves the upper bits zero. */
    if (ev == -1)
        return;

    /* $10154 and $10160 are two separate falls-through, not a
     * nested test: either one sends control to the flag arm. */
    if (rd_w(mem, b->timer) != 0 && (uint16_t)ev == 255u) {
        wr_w(mem, b->timer, 0);
        return;
    }

    if (mem[b->flag] != 0 && ((uint16_t)ev & 7u) == 0) {
        mem[b->flag] = 0;
        mem[b->count] = 0;
        return;
    }

    /* $10186 is an addq.b, so this wraps at 255. */
    mem[b->count] = (uint8_t)(mem[b->count] + 1u);
}
