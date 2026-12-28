/* $13966: what fires when a marble enters a new region of a level.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AN EVENT AND ITS HANDLER, which is the only way the body makes sense.
 * $1365C is the detector: it recomputes the record's byte at +$1B from
 * the per-level boundary table at $1EB16 whenever the marble's tile
 * changes, and its last act is
 *
 *     if (saved == rec->region) { return; }
 *     FUN_00013966(rec);
 *
 * so this routine runs ONLY on the frame that byte takes a new value.
 * That is why its flag bits are one-shots: a region's cue belongs to
 * ARRIVING somewhere, not to being there, and the detector fires once
 * per crossing while the bits stop a second crossing repeating it.
 *
 * +$1B IS THE REGION, NOT A SPAWN ATTRIBUTE. The spawn point supplies
 * its first value and $1365C assigns every one after that; see the note
 * on the field in players.h. It was called spawn_attr until this
 * routine's caller was read, which named the initializer and not the
 * field. sis_respawn_attr keeps its own name, being the seed.
 *
 * LEVELS 3 AND 4 ONLY. $1397C and $139C0 compare the level word against
 * 4 and then 3, so only those two levels have regions with anything
 * attached; on any other level the routine returns having done nothing.
 * That is most of its calls.
 *
 * ONE ARGUMENT AND IT READS ONE BYTE OF IT. $1396A takes the record from
 * $14(SP) and every use is `(0x1b,A2)`. Everything it changes is global:
 * the two sound cells, and the drive records it walks on level 3.
 *
 * src/region.c AND NOT setup.c, THOUGH $2591A CALLS IT TOO. The respawn
 * path is this routine's other caller and reaches it on every level, but
 * what the body does is regional rather than per-slot, and $1365C
 * belongs beside it here when its turn comes. Keeping it out of setup.c
 * is also what lets tests/test_setup.c stand a counting stub in its
 * place, so group N can still say the setup called it once without also
 * running a 25-record walk.
 */

#ifndef SISYPHUS_REGION_H
#define SISYPHUS_REGION_H

#include <stdint.h>

struct sis_player_rec;

void sis_region_entered(const struct sis_player_rec *rec);

/* $1365C, THE DETECTOR THE NOTE ABOVE DESCRIBES. One player record, no
 * answer: if the marble changed tile this frame, find the boundary it
 * stepped off and write the region on the side it landed. */
void sis_region_update(struct sis_player_rec *rec);

/* $1BBAA. No arguments and no answer. Marks +$CB on every live marble
 * when one of them is in a region the level lists, at most once a level
 * and only when the level's draw beat its threshold. region.c carries
 * the reading of all three gates. */
void sis_mark_regions(void);

#endif /* SISYPHUS_REGION_H */
