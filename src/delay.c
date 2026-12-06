/* Interruptible frame delay: pace up to n frames, aborting when the
 * master state stops matching the snapshot. Structured with break;
 * the original sets the counter to 0 and lets the decrement run to
 * -1, which exits the same way after the same number of waits. */
#include "delay.h"
#include "frame.h"

void sis_delay(unsigned int n, volatile uint8_t *tick,
               volatile uint8_t *counter,
               const volatile uint8_t *master, uint8_t snapshot)
{
    while (n != 0) {
        sis_frame_wait(tick, counter);
        if (*master != snapshot) {
            break;
        }
        --n;
    }
}
