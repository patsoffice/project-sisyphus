/* Frame pacer (FUN_00028dea): clear the VBLANK tick, spin for the
 * next one, bump the frame counter. The tick write and the spin read it through
 * volatile so the compiler cannot lift them out of the loop. */
#include "frame.h"

void sis_frame_wait(volatile uint8_t *tick, volatile uint8_t *counter)
{
    *tick = 0;
    while (*tick == 0) {
    }
    *counter = (uint8_t)(*counter + 1u);
}
