/* Host parity tests for src/interp.c. The two hex vectors come from
 * the model; the ramp checks pin the index math by hand. */
#include <stdint.h>
#include <stdio.h>

#include "interp.h"

static int failures = 0;

static void check(const char *label, uint16_t x,
                  const uint8_t *table, uint16_t want)
{
    uint16_t got = sis_table_lookup(x, table);

    if (got != want) {
        printf("FAIL %s: x=%u got %u want %u\n", label, x, got, want);
        failures++;
    } else {
        printf("ok %s -> %u\n", label, got);
    }
}

int main(void)
{
    /* t[i] = 100*i, big-endian shorts, 40 entries. */
    static uint8_t ramp[80];
    static uint8_t flat[80];
    unsigned int i;

    for (i = 0; i < 40; i++) {
        ramp[(size_t)(2 * i)] = (uint8_t)((100u * i) >> 8);
        ramp[(size_t)(2 * i) + 1] = (uint8_t)((100u * i) & 0xFFu);
        flat[(size_t)(2 * i)] = 0x13u;
        flat[(size_t)(2 * i) + 1] = 0x88u;
    }

    /* Index (x >> 10) - 12: x=0x3200 -> row 0, low 0x200. */
    check("ramp-base", 0x3200u, ramp, 0x32u);
    check("ramp-frac", 0x33FFu, ramp, 0x63u);
    /* Constant table returns the constant whatever the fraction. */
    check("flat-lo", 0x3200u, flat, 0x1388u);
    check("flat-hi", 0x37FFu, flat, 0x1388u);
    /* Row 1 exactly: (0x3400 >> 10) - 12 = 1, low 0. */
    check("ramp-row1", 0x3400u, ramp, 100u);
    /* Descending table: the blend uses the signed diff, and an
     * index below row 0 reads the words before the base. */
    {
        static const uint8_t desc[8] = {
            0x40, 0x00, 0x3F, 0x00, 0x3E, 0x00, 0x3D, 0x00
        };

        check("desc-neg", 0x2800u, desc + 4, 0x4000u);
        check("desc-neg-frac", 0x29FFu, desc + 4, 0x3F80u);
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all interp tests pass\n");
    return 0;
}
