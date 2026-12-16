/* Interpolated table lookup: index (x >> 10) - 12, linear blend
 * on the low 10 bits. One source serves the 68010 (big-endian
 * shorts) and the host (explicit byte composition). */
#include <stddef.h>

#include "interp.h"

#include "cpuops.h"
#include "membus.h"

uint16_t sis_table_lookup(uint16_t x, const uint8_t *table)
{
    int i = (int)(x >> 10) - 12;
    int16_t lo = (int16_t)rd_be16(table + (ptrdiff_t)(i * 2));
    int16_t hi = (int16_t)rd_be16(table + (ptrdiff_t)(i * 2) + 2);
    int16_t frac = (int16_t)(x & 0x3FFu);
    /* A WORD SUBTRACT, as $1C61E has it, and as sis_1c61e - this
     * routine's other spelling - already had: a pair straddling the
     * 16-bit wrap gives a wrapped difference. In 32 bits it was a
     * different answer on that pair AND a __mulsi3, because GCC
     * cannot narrow a 32-bit difference of two words back to one. */
    int16_t d = (int16_t)((uint16_t)hi - (uint16_t)lo);

    return (uint16_t)((int)lo + (muls_w(frac, d) >> 10));
}
