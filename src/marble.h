/* The two type $02 marble records: $15A12, the spawn on a region move,
 * $1599A, the free record it asks for, and $159D8, the path test that
 * goes with it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_MARBLE_H
#define SISYPHUS_MARBLE_H

#include <stdint.h>

struct sis_marble_rec;
struct sis_player_rec;

/* $15A12. The region moved from and the region moved to, each a long
 * read as a byte. It spawns the marbles the move brings into play and
 * tells the live ones that their own bound was crossed. marble.c has
 * the detail. */
void sis_marble_spawn(int32_t from, int32_t to);

/* $158F6. One marble record and no answer: two countdowns ticked, then
 * either the status-2 chain or the common tail of three. $158CC is the
 * only call site and hands it each record in turn. */
void sis_marble_dispatch(struct sis_marble_rec *rec);

/* $121B8. ONE RECORD'S FRAME, and it takes a PLAYER record rather
 * than a marble one: $253EC reaches it with a player slot at four
 * computed call sites, and it tests the pointer against both slots
 * itself. $158F6 passes a marble record cast to this type, which is
 * what it already does for three other callees. */
struct sis_player_rec;
void sis_marble_walk(void);

/* $1599A. No arguments. The address of a marble record not in play, or
 * $FFFFFFFF when both are: an address rather than a pointer because the
 * ROM's own answer for neither is -1, and $15A42 compares against it. */
uint32_t sis_marble_free(void);

/* $159D8. One spawn entry. Nonzero when a marble already in play holds
 * the path that entry names, which is $15A12's reason to pass it by. */
struct sis_marble_spawn;

int32_t sis_marble_path_taken(const struct sis_marble_spawn *entry);

struct sis_marble_rec;

/* $15BD0. A marble record and two flags, each a long read as a byte.
 * `kill` takes the record out of play and off the display list;
 * `players` runs sequence 3 on every player that is neither dead nor
 * in state 2. THE NAME IS OURS: the ROM's two arms share nothing but
 * the call, and marble.c says which caller asks for which. */
void sis_marble_despawn(struct sis_marble_rec *rec, int32_t players,
                        int32_t kill);

#endif /* SISYPHUS_MARBLE_H */
