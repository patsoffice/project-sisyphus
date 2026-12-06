/* Interpolated table lookup: index (x >> 10) - 12, linear blend
 * on the low 10 bits. One source serves the 68010 (big-endian
 * shorts) and the host (explicit byte composition). */
#include "interp.h"

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)((uint16_t)p[0] << 8) | p[1]);
}

uint16_t sis_table_lookup(uint16_t x, const uint8_t *table)
{
    unsigned int i = (unsigned int)(x >> 10) - 12u;
    uint16_t lo = rd_be16(table + i * 2u);
    uint16_t hi = rd_be16(table + i * 2u + 2u);
    uint16_t frac = (uint16_t)(x & 0x3FFu);
    uint16_t diff = (uint16_t)(hi - lo);

    return (uint16_t)(lo + (uint16_t)(((unsigned int)frac * diff) >> 10));
}
