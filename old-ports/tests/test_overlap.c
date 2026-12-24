/* Host parity tests for src/overlap.c. Vectors come from the
 * independent Python model after its outer branches were corrected
 * against a hand-decoded branch trace: the first version passed
 * with swapped sum branches because no vector isolated them. The
 * disjab/disjba cases below do. */
#include <stdint.h>
#include <stdio.h>

#include "overlap.h"

static int failures = 0;

static void check(const char *label, const int16_t a[6],
                  const int16_t b[6], int want)
{
    int got = sis_overlap(a, b);

    if (got != want) {
        printf("FAIL %s: got %d want %d\n", label, got, want);
        failures++;
    } else {
        printf("ok %s -> %d\n", label, got);
    }
}

int main(void)
{
    static const int16_t same[6] = {0, 0, 0, 10, 10, 10};
    static const int16_t box_a[6] = {0, 0, 0, 4, 4, 4};
    static const int16_t box_b[6] = {5, 0, 0, 9, 4, 4};
    static const int16_t touch_a[6] = {0, 0, 0, 5, 5, 5};
    static const int16_t touch_b[6] = {5, 0, 0, 9, 5, 5};
    static const int16_t ysep_a[6] = {0, 0, 0, 9, 4, 4};
    static const int16_t ysep_b[6] = {0, 5, 0, 9, 9, 4};
    static const int16_t zsep_a[6] = {0, 0, 0, 9, 9, 4};
    static const int16_t zsep_b[6] = {0, 0, 5, 9, 9, 9};
    static const int16_t zover_a[6] = {0, 0, 0, 9, 9, 9};
    static const int16_t zover_b[6] = {0, 0, 5, 9, 9, 12};
    static const int16_t lo[6] = {0, 0, 0, 1, 1, 1};
    static const int16_t hi[6] = {10, 10, 10, 11, 11, 11};

    check("same", same, same, 1);
    check("before", box_a, box_b, 0);
    check("after", box_b, box_a, 1);
    check("touch", touch_a, touch_b, 0);
    check("ysep", ysep_a, ysep_b, 0);
    check("zsep", zsep_a, zsep_b, 0);
    check("zover", zover_a, zover_b, 1);
    check("disjab", lo, hi, 0);
    check("disjba", hi, lo, 1);

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all overlap tests pass\n");
    return 0;
}
