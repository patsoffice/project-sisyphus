/* rlink.h - $40076E's triplet filler.
 *
 * sis_rlinks is shared scratch: $1CABA follows links through it and
 * $1D06A fills it with triplets, two routines using one buffer at
 * different times. This file is the filling side. */
#ifndef SISYPHUS_RLINK_H
#define SISYPHUS_RLINK_H

#include <stdint.h>

/* $1D06A. Turn one number into up to four triplets of words, written
 * into sis_rlinks from the triplet the number names. */
void sis_rlink_fill(int16_t n);

#endif /* SISYPHUS_RLINK_H */
