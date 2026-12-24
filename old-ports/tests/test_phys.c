/* Host parity tests for src/phys.c.
 *
 * FIVE BLOCKS STOOD HERE AND FOUR OF THEM TESTED RETIRED PORTS. The
 * quantize, publish, walker-cache, ground and scroll vectors all drove
 * second ports of $1BB50, $1BAB2, $1CABA, $1CC62 and $1B9CC, whose
 * surviving ports are sis_pubsplit, sis_rbab2, sis_rcaba, sis_rground
 * and sis_rscroll - every one of them tested in tests/test_respawn.c
 * and tests/test_slots.c, so no vector is lost here. The walker's
 * modeled cache is v_caba's two arms, down to the same $E3, and the
 * ground query's two slopes are v_h0's.
 *
 * THE SCROLL BLOCK IS WORTH ITS OWN LINE as the reason to distrust a
 * green fixture. It staged `slot[0x16] = '/'` to reach the speed-bonus
 * branch, because the port read the class byte there; the ROM reads it
 * at +$58 ($1B9FE), and +$16 is the low half of the `ground` long the
 * same routine reads as a height two instructions earlier. The fixture
 * was written from the port and so could only ever confirm it.
 *
 * What is left is the windrose, whose port is $25B40 and is this file's
 * alone. Its vectors are hand-computed from the decompile. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "phys.h"
#include "records.h"   /* sis_player_rec and the be accessors */

static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
}

int main(void)
{
    /* Direction tables land shifted exactly like the ROM bytes. */
    {
        static uint8_t slot[0x100];
        static const int8_t d4[8] = { 2, 2, 0, -2, -4, -2, 0, 4 };
        static const int8_t d5[8] = { 2, -2, -4, -2, 0, 2, 4, 0 };
        /* THE RECORD, not an image and an offset. Every check below
         * named a bare offset into the same bytes the routine was
         * already reaching through SIS_PLAYER_AT, so a wrong one here
         * was invisible on both sides. */
        struct sis_player_rec *rec = (struct sis_player_rec *)slot;

        memset(slot, 0xAA, sizeof slot);
        sis_windrose(rec, d4, d5);
        check(rec->rose_sel == 0, "windrose mode clear");
        check(rec->rose[SIS_ROSE_X][0] == 0x1000, "windrose vec0 x");
        check(rec->rose[SIS_ROSE_Y][0] == 0x1000, "windrose vec0 y");
        check(rec->rose[SIS_ROSE_X][3] == 0xF000, "windrose vec3 x");
        check(rec->rose[SIS_ROSE_Z][0] == 0, "windrose zero pair");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all phys tests pass\n");
    return 0;
}
