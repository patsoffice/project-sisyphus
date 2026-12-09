/* Interpolated table lookup: index (x >> 10) - 12, linear blend
 * on the low 10 bits. One source serves the 68010 (big-endian
 * shorts) and the host (explicit byte composition). */
#include <stddef.h>

#include "interp.h"

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)((uint16_t)p[0] << 8) | p[1]);
}

uint16_t sis_table_lookup(uint16_t x, const uint8_t *table)
{
    int i = (int)(x >> 10) - 12;
    int16_t lo = (int16_t)rd_be16(table + (ptrdiff_t)(i * 2));
    int16_t hi = (int16_t)rd_be16(table + (ptrdiff_t)(i * 2) + 2);
    int frac = (int)(x & 0x3FFu);
    int d = (int)hi - (int)lo;

    return (uint16_t)((int)lo + ((frac * d) >> 10));
}
