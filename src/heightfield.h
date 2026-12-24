/* The height field: the terrain under a record. See heightfield.c. */
#ifndef SIS_HEIGHTFIELD_H
#define SIS_HEIGHTFIELD_H

#include "records.h"

/* $1BAB2. Ghidra reads it as `undefined FUN_0001bab2(void)`, which is
 * its usual answer for a routine whose one argument arrives on the
 * stack: $1BAB6 reads it from $C(SP). The head rather than a player
 * record because the three fields it touches are the shared prefix,
 * and five different record types reach this routine. */
void sis_query_point(const struct sis_rec_head *rec);

/* $1BB50. No arguments: it reads the published point out of the cells
 * and writes the tile, sub-tile and slope back into cells, which is why
 * every caller is a bare call. */
void sis_quantize(void);

/* $1CABA. No arguments either: it reads the tile pair and the level
 * record out of cells and writes sis_heightgrid. */
void sis_refill_grid(void);

#endif /* SIS_HEIGHTFIELD_H */
