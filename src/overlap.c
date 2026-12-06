/* Extent overlap test. Returns 0 when box a separates before box b
 * on the summed corners or on any single axis (the b-side tests),
 * and 1 otherwise, including overlap and b-before-a. The nesting
 * mirrors the original: two coarse sum rejects, then the per-axis
 * chain in y, x, z order. */
#include "overlap.h"

int sis_overlap(const int16_t a[6], const int16_t b[6])
{
    int amin;
    int amax;
    int bmin;
    int bmax;

    amin = (int)a[0] + (int)a[1] + (int)a[2];
    amax = (int)a[3] + (int)a[4] + (int)a[5];
    bmin = (int)b[0] + (int)b[1] + (int)b[2];
    bmax = (int)b[3] + (int)b[4] + (int)b[5];

    if (amax <= bmin) {
        return 0;
    }
    if (bmax <= amin) {
        return 1;
    }
    if (!(b[1] < a[4])) {
        return 0;
    }
    if (!(a[1] < b[4])) {
        return 1;
    }
    if (!(b[0] < a[3])) {
        return 0;
    }
    if (!(a[0] < b[3])) {
        return 1;
    }
    if (!(b[2] < a[5])) {
        return 0;
    }
    return 1;
}
