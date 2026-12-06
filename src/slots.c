/* Slot index stamper: index byte plus zeroed status for every slot
 * in each bank. The marble bank additionally zeroes the two longs
 * and the flag byte the orientation code fills in. */
#include "slots.h"

static uint16_t setup_u16(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1]);
}

static void setup_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1] = (uint8_t)v;
}

static void setup_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

void sis_setup(struct sis_setup *t)
{
    uint8_t *pu = t->mem + t->slot_base;
    uint16_t n = setup_u16(t->mem, t->count_addr);
    uint16_t s;

    for (s = 0; s != n; s++) {
        if (pu[0x18] != 3)
            pu[0x18] = 0;
        if (pu[0x18] != 0) {
            uint16_t u1 =
                setup_u16(t->mem, t->pos_base + 0x14u + (uint32_t)s * 2u);
            int32_t g;

            pu[0x70] = 0xFF;
            pu[0x71] = 0xFF;
            setup_put32(pu, 0x0C,
                        (uint32_t)((int32_t)((u1 >> 8) & 0xFFu) * 0x80000 + 0x40000));
            setup_put32(pu, 0x10,
                        (uint32_t)((int32_t)(u1 & 0xFFu) * 0x80000 + 0x40000));
            setup_put16(t->mem, t->hi_addr, 0xFFFF);
            setup_put16(t->mem, t->lo_addr, 0xFFFF);
            sis_publish(pu, t->pst, t->wt);
            g = sis_ground(t->pst, 0, t->wt);
            setup_put32(pu, 0x14, (uint32_t)g);
            setup_put16(pu, 0xC4, 0);
            pu[0x1B] = 0;
            setup_put32(pu, 0x08, 0);
            setup_put32(pu, 0x04, 0);
            setup_put32(pu, 0x00, 0);
            pu[0x57] = 0;
            pu[0x56] = 0;
            pu[0x1A] = 0;
            pu[0x18] = 1;
            setup_put32(pu, 0x5A, 0);
            pu[0x36] = 0;
            pu[0x58] = 0;
            pu[0xCB] = 0;
            pu[0xD8] = 0;
            pu[0x67] = 0;
            pu[0xD1] = 0;
            setup_put32(pu, 0x26, 0);
            setup_put32(pu, 0x22, 0);
            sis_windrose(pu, t->d4, t->d5);
            sis_scroll(pu, 0, t->pst, t->scroll_ref, t->wt);
            sis_orient(pu, t->orient);
            sis_gate(pu, s < 2, t->sst, t->sight);
            sis_spawn(t->slots, t->list, 1, pu[0x19], t->ext);
            if ((int16_t)setup_u16(t->mem, t->state_addr) < 2)
                setup_put16(pu, 0x6A, 0);
            pu[0x6C] = 9;
            pu[0x6E] = 0xFF;
            if (setup_u16(t->mem, t->state_addr) == 3) {
                pu[0x58] = pu[0x19] == 0 ? 0x17 : 0x18;
                pu[0x59] = 0xFF;
            }
        }
        pu += 0xE2;
    }
}

void sis_stamp_slots(const struct sis_slot_bank *banks, size_t n)
{
    for (; n != 0; --n, ++banks) {
        uint8_t *p = banks->base;
        unsigned int i;

        for (i = 0; i < banks->count; ++i) {
            unsigned int k;

            p[0x18] = 0;
            if (banks->marble) {
                for (k = 0; k < 4; ++k) {
                    p[0x0C + k] = 0;
                    p[0x10 + k] = 0;
                }
                p[0x1F] = 0;
            }
            p[0x19] = (uint8_t)i;
            p += banks->stride;
        }
    }
}
