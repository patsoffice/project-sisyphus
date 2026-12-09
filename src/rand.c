/* See rand.h for the contract. The operation order below follows the
 * original instruction by instruction: the do-while always steps at
 * least once, the mask is the low half of the rotated long, and the
 * reduction is a subtract loop, not a divide. */
#include "rand.h"

uint16_t sis_rand(uint16_t *state, uint16_t n)
{
    uint32_t mask = 0xFFFF0000u;
    uint16_t work = n;
    uint16_t shifted;
    uint16_t result;

    do {
        uint16_t mixed;
        /* Feedback is the XOR of the two state bytes, forced through
         * 0x40 when both are zero so a zero state still advances. */
        mixed = (uint16_t)(((uint16_t)(*state & 0xFFu) ^
                            (uint16_t)((*state >> 8) & 0xFFu)) & 0xFFu);
        if (mixed == 0) {
            mixed = 0x40u;
        }
        *state = (uint16_t)(((uint16_t)(*state << 1)) |
                            (uint16_t)((mixed >> 6) & 1u));
        mask = (mask << 1) | (mask >> 31);
        shifted = (uint16_t)(work >> 1);
        work = shifted;
    } while (shifted != 0);

    if (n == 0) {
        return 0;
    }
    result = (uint16_t)((uint16_t)(mask & 0xFFFFu) & *state);
    while (result >= n) {
        result = (uint16_t)(result - n);
    }
    return result;
}
