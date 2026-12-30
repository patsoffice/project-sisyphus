/* rlink.h - $40076E's triplet filler.
 *
 * sis_rlinks is shared scratch: $1CABA follows links through it,
 * $1D06A fills it with triplets, and $11AC2 seeds it from ROM before
 * either reads a word. Three routines on one buffer at different
 * times. This file is the writing side of it, both writers. */
#ifndef SISYPHUS_RLINK_H
#define SISYPHUS_RLINK_H

#include <stdint.h>

/* $1D06A. Turn one number into up to four triplets of words, written
 * into sis_rlinks from the triplet the number names. */
void sis_rlink_fill(int16_t n);

/* $11AC2. No arguments. Copy sis_rlinkseed over sis_rlinks, 66 words,
 * which is the whole of the seed and the first $84 bytes of a buffer
 * that is $202 long. */
void sis_rlink_seed(void);

/* $1D370, carried by tools/romdata.py: the $84 bytes that seeding
 * copies, as 22 records of three words. Bytes and not words because
 * the copy is a word copy over a byte length and the routine's own
 * asm walks the pointer. */
extern const uint8_t sis_rlinkseed[132];

#endif /* SISYPHUS_RLINK_H */
