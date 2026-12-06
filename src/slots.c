/* Slot index stamper: index byte plus zeroed status for every slot
 * in each bank. The marble bank additionally zeroes the two longs
 * and the flag byte the orientation code fills in. */
#include "slots.h"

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
