/* Extent overlap test. Returns 0 when box a separates before box b
 * on the summed corners or on any single axis (the b-side tests),
 * and 1 otherwise, including overlap and b-before-a. The nesting
 * mirrors the original: two coarse sum rejects, then the per-axis
 * chain in y, x, z order. */
#include "overlap.h"

#include "membus.h"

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

/* MOVED HERE FROM slots.c, because this is $1A80A's home and
 * sis_overlap above is the same routine in the other shape. The
 * move was forced by the layering: olist.c's sort compares records
 * IN PLACE through this now rather than copying six words per
 * record onto the stack first - worth 108 of $1A7A8's cycles - and
 * olist sits below slots, so calling it there would drag slots.c
 * into every binary that links olist. Every binary that links
 * slots.c already links this one. */
/* -O2 AND POINTERS, measured in order: 1.28x against the ROM, 1.21x
 * at -O2, 1.17x once both record bases are pointers rather than twelve
 * index computations. 527 cycles to 499 to 483.
 *
 * THE REMAINING 72 WERE THE CALL BOUNDARY, and most of them are gone:
 * this took `mem` as an argument that is always null in this image, so
 * the shim pushed a long for it and the body added it to every access.
 * Reading through SIS_AT instead took 411-vs-483 to 411-vs-365 - 1.17x
 * to 0.88x, FASTER than the ROM - which is the same systemic cost the
 * small routines pay ($28608 at 2.40x, $28C38 at 2.74x) and the reason
 * a routine entering ROM3 drops `mem` as part of arriving. */
__attribute__((optimize("O2")))
int sis_boxover(const uint8_t *a, const uint8_t *b)
{
    /* Both arguments are RECORD bases with the box at +2, which
     * is what $1A80A does: A1 is read at +2 through +$C at
     * $1A816 and A0 at the same offsets at $1A842. A record's
     * +0 and +1 are its flavour and index bytes, and sis_extents
     * puts the box at rec+2 to match. */
    /* THROUGH SIS_AT, NOT A PASSED BASE. `mem` was a parameter the
     * shim filled with NULL, which cost a pushed long per call - and
     * when olist.c's sort tried supplying SIS_AT(0) instead, `mem + a`
     * became arithmetic on a LITERAL null pointer, which is undefined
     * and which GCC acted on once it could see the constant: the
     * substituted $1A7A8 stopped matching the ROM. Reading through
     * SIS_AT has neither problem. */
    /* The SIS_AT pair moved OUT to the callers, so that a caller with
     * a local can hand one over - see overlap.h. The two that hold real
     * record addresses do exactly what these two lines did. */
    const uint8_t *pa = a;
    const uint8_t *pb = b;
    int16_t x1 = (int16_t)rd_be16(pa + 2);
    int16_t y1 = (int16_t)rd_be16(pa + 4);
    int16_t z1 = (int16_t)rd_be16(pa + 6);
    int16_t xw1 = (int16_t)rd_be16(pa + 8);
    int16_t yh1 = (int16_t)rd_be16(pa + 10);
    int16_t zd1 = (int16_t)rd_be16(pa + 12);
    int16_t x2 = (int16_t)rd_be16(pb + 2);
    int16_t y2 = (int16_t)rd_be16(pb + 4);
    int16_t z2 = (int16_t)rd_be16(pb + 6);
    int16_t xw2 = (int16_t)rd_be16(pb + 8);
    int16_t yh2 = (int16_t)rd_be16(pb + 10);
    int16_t zd2 = (int16_t)rd_be16(pb + 12);

    if (x2 + y2 + z2 < xw1 + yh1 + zd1) {
        if (x1 + y1 + z1 < xw2 + yh2 + zd2) {
            if (y2 < yh1) {
                if (y1 < yh2) {
                    if (x2 < xw1) {
                        if (x1 < xw2) {
                            if (z2 < zd1)
                                return 1;
                            return 0;
                        }
                        return 1;
                    }
                    return 0;
                }
                return 1;
            }
            return 0;
        }
        return 1;
    }
    return 0;
}
