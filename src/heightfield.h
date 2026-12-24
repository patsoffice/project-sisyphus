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

#endif /* SIS_HEIGHTFIELD_H */
