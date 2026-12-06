/* Sprite emitter: two script formats share one row loop each.
 * The 0xFF form packs the stepped pack from byte 3 plus the
 * sprite x byte and dx, holding y from byte 2 plus the sprite y
 * byte and dy; the plain form steps the other pack from bytes 1
 * and 4 plus the base. Both append one triplet per row plus the
 * running index word and bump the entry count.
 */
#include "display.h"

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void append(struct sis_emit *e, uint16_t fa, uint16_t fe,
                   uint16_t f6)
{
    *e->fa++ = fa;
    *e->fe++ = fe;
    *e->f6++ = f6;
    *e->ib++ = (int16_t)*e->count;
    *e->count = (uint16_t)(*e->count + 1u);
}

void sis_emit_sprite(const uint8_t *mem, uint32_t spr, int16_t dx,
                     int16_t dy, uint16_t flags, struct sis_emit *e)
{
    uint32_t scr;
    const uint8_t *sc;
    int flip;
    uint16_t fbits;
    int step;
    int8_t count;
    int8_t sx;
    int8_t sy;

    if (spr == SIS_EMIT_SKIP) {
        return;
    }
    scr = rd_be32(mem + spr + 8);
    flip = (int)(scr & 1u);
    sc = mem + (scr & 0xFFFFFFFEu);
    sx = (int8_t)mem[spr];
    sy = (int8_t)mem[spr + 1];
    if (flip == 0) {
        fbits = 0;
        step = 0x100;
    } else {
        fbits = 0x8000;
        step = -0x100;
    }
    if (sc[0] == 0xFF) {
        /* Counted form: stepped pack from byte 3, y part fixed. */
        uint16_t ypart = (uint16_t)(((int)sy + (int)dy + (int)(int8_t)sc[5]) * 0x20 & 0x3FE0);
        uint16_t xhi = (uint16_t)(fbits & 0xFF00u);
        uint16_t xpack;

        count = (int8_t)sc[2];
        xpack = (uint16_t)(((int)(int8_t)sc[3] + (int)sx + (int)dx) * 0x20 & 0x3FE0);
        for (;;) {
            uint16_t f6 = (uint16_t)((uint16_t)(xhi | sc[4]) | ypart);

            append(e, (uint16_t)(flags | rd_be16(sc + 6)), xpack, f6);
            xhi = (uint16_t)(f6 & 0xFF00u);
            xpack = (uint16_t)(xpack + step);
            sc += 4;
            count = (int8_t)(count - 1);
            if (count == 0) {
                break;
            }
        }
    } else {
        /* Plain form: stepped y pack, fixed x pack. */
        int8_t cx = (int8_t)sc[2];
        int8_t cy = (int8_t)sc[3];
        const uint8_t *pw = sc + 4;
        uint16_t pack = (uint16_t)(((int)(int8_t)sc[1] + (int)sx + (int)dx) * 0x20 & 0x3FE0);
        uint16_t f6hi = (uint16_t)((uint16_t)cx | (uint16_t)(fbits & 0xFF00u));

        count = (int8_t)sc[0];
        for (;;) {
            uint16_t f6 = (uint16_t)(f6hi | (uint16_t)(((int)cy + (int)sy + (int)dy) * 0x20 & 0x3FE0));

            append(e, (uint16_t)(flags | rd_be16(pw)), pack, f6);
            pw += 2;
            pack = (uint16_t)(pack + step);
            count = (int8_t)(count - 1);
            if (count == 0) {
                break;
            }
        }
    }
}
