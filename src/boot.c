/* Cartridge boot helpers: the entry init and the attract poller. */
#include "boot.h"

#include "membus.h"

void sis_100e0(const struct sis_boot *b,
               struct bios_vmode *stage)
{
    uint16_t opt = at_u16(b->opt);

    /* $100E0 pushes a zero and then the option word, so $4D98 sees
     * the option at sp+6 and the zero at sp+10. */
    bios_vmode(&b->slice, stage, opt, 0);

    at_put16(b->tick, (uint16_t)(at_u16(b->tick) + 1u));
    *SIS_AT(b->flag) = 0;
    at_put16(b->timer, 300);
}

void sis_10146(const struct sis_boot *b)
{
    int32_t ev = bios_popev(&b->slice);

    /* $1014C compares the whole long, which only the empty answer
     * matches: a popped byte leaves the upper bits zero. */
    if (ev == -1)
        return;

    /* $10154 and $10160 are two separate falls-through, not a
     * nested test: either one sends control to the flag arm. */
    if (at_u16(b->timer) != 0 && (uint16_t)ev == 255u) {
        at_put16(b->timer, 0);
        return;
    }

    if (at_b(b->flag) != 0 && ((uint16_t)ev & 7u) == 0) {
        *SIS_AT(b->flag) = 0;
        *SIS_AT(b->count) = 0;
        return;
    }

    /* $10186 is an addq.b, so this wraps at 255. */
    *SIS_AT(b->count) = (uint8_t)(at_b(b->count) + 1u);
}
