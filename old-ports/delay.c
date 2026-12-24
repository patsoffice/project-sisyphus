/* Interruptible frame delay (FUN_00028db8): pace up to n frames,
 * aborting when the master state stops matching the snapshot. Structured with break;
 * the original sets the counter to 0 and lets the decrement run to
 * -1, which exits the same way after the same number of waits. */
#include "delay.h"
#include "frame.h"

void sis_delay(int16_t n, volatile uint8_t *tick,
               volatile uint8_t *counter,
               const volatile uint8_t *master)
{
    /* $28DC0 snapshots the BYTE at $400391 - the low half of the
     * master word at $400390 - and $28DD4 compares it against the
     * whole WORD, sign extended by $28DD2. A master value with a
     * non-zero high byte, or a low byte of $80 or over, therefore
     * aborts the wait on the first pass even though the low byte
     * never changed.
     *
     * Not reachable today: every write to $400390 in the ROM is a
     * word write of 0 to 6 - the immediates at $117E4, $253B0 and
     * $28B72, the clr.w at $1477E, $16DC6 and $16DE2, and the
     * a3-relative stores at $110E4, $111E8, $112E8, $113C0,
     * $113CC, $1141A, $289B6 and $289E2. The width is modelled
     * anyway, because nothing here guarantees it stays that way.
     *
     * n is a signed word too: $28DBC reads it with move.w and
     * $28DE2 loops on bgt, so a negative count waits zero times
     * rather than the 65535 an unsigned one would. */
    int16_t snapshot = (int8_t)master[1]; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)

    while (n > 0) {
        int16_t cur;

        sis_frame_wait(tick, counter);
        cur = (int16_t)(uint16_t)(((uint16_t)master[0] << 8) |
                                  master[1]);
        if (cur != snapshot) {
            break;
        }
        --n;
    }
}
