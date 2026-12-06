/* Host tests for src/slots.c. Scratch buffers stand in for the
 * work-RAM tables; the test checks counts, strides, indices, and
 * the marble extras. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "slots.h"

static int failures = 0;

static void check_bank(const char *label, const uint8_t *base,
                       unsigned int count, unsigned int stride, int marble)
{
    unsigned int i;

    for (i = 0; i < count; ++i) {
        const uint8_t *p = base + i * stride;
        unsigned int k;

        if (p[0x19] != (uint8_t)i) {
            printf("FAIL %s slot %u: index %u\n", label, i, p[0x19]);
            failures++;
        }
        if (p[0x18] != 0) {
            printf("FAIL %s slot %u: status %u\n", label, i, p[0x18]);
            failures++;
        }
        if (marble) {
            for (k = 0; k < 4; ++k) {
                if (p[0x0C + k] != 0 || p[0x10 + k] != 0) {
                    printf("FAIL %s slot %u: long not zero\n",
                           label, i);
                    failures++;
                }
            }
            if (p[0x1F] != 0) {
                printf("FAIL %s slot %u: flag %u\n", label, i, p[0x1F]);
                failures++;
            }
        }
    }
    printf("ok %s\n", label);
}

int main(void)
{
    static uint8_t plain[4 * 0x38];
    static uint8_t marble[3 * 0x56];
    static const struct sis_slot_bank banks[] = {
        {plain, 4, 0x38, 0},
        {marble, 3, 0x56, 1},
    };

    memset(plain, 0xAA, sizeof plain);
    memset(marble, 0xAA, sizeof marble);
    sis_stamp_slots(banks, 2);
    check_bank("plain", plain, 4, 0x38, 0);
    check_bank("marble", marble, 3, 0x56, 1);

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all slots tests pass\n");
    return 0;
}
