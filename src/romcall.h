/* Calls into Atari's own ROM, for routines not yet rewritten.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A rewritten routine still calls what it called before, and most of
 * what it calls has not been rewritten yet. Those routines exist: the
 * ROM is in the machine at its own addresses, and a routine in the ROM3
 * window can reach them with an ordinary call. So an unported callee is
 * not a reason to port its whole closure first.
 *
 * NO ASSEMBLY, for the same reason the shims need none: the ROM's
 * routines take their arguments as longs on the stack and answer in D0,
 * which is the m68k C convention, and the caller pops. A call through a
 * constant function pointer compiles to exactly the `jsr` the ROM's own
 * caller used.
 *
 * EVERY SIGNATURE BELOW IS READ OFF THE PUSHES AT THE CALL SITE, and
 * the arity is the thing to get right: the old ports had $1281C taking
 * three arguments where the ROM pushes ONE, and $18E6C taking four
 * where it pushes two. Each entry names the instruction it came from.
 * The stack arithmetic is the cross-check: $259B4 pushes 4+4+4+8+4+4+8
 * and then pops once with `lea (0x24,SP),SP`, which is 36, so no entry
 * here can be wrong without that sum breaking.
 *
 * THE RECORD TYPE IS THE CALLER'S, not necessarily the routine's. These
 * are declared as the player record because $259B4 hands each of them
 * its A2, which is a player record. A routine that also walks another
 * record type keeps its own declaration where that caller lives.
 */
#ifndef SISYPHUS_ROMCALL_H
#define SISYPHUS_ROMCALL_H

#include <stdint.h>

#include "players.h"
#include "display_mob.h" /* struct sis_mob, for $1A80A's record pointer */

#ifdef __m68k__

/* The ROM is at its own addresses on the board, so the call is direct.
 * `static inline` rather than exported functions on purpose: these are
 * not ports of the routines they reach, and an exported `sis_1bab2`
 * would be counted by tools/coverage.py as a port of $1BAB2 that does
 * not exist. Nothing here should move the port count. */
#define SIS_ROM_FN(addr, type) ((type)(uintptr_t)(addr))

/* $1BB50, $1CABA AND $1CC62 WERE ALL HERE and all three are gone: they
 * are sis_quantize, sis_refill_grid and sis_ground in heightfield.c, so
 * their callers reach them as ordinary C calls. The first two took no
 * arguments, which is what let them go one at a time: the cells they
 * work through are the interface, so a half-ported chain and a whole
 * one read the same.
 *
 * $1CC62 DID TAKE ONE, and it went just as easily because the argument
 * is a flag rather than a pointer into something unported. That is the
 * shape to look for in what is left below: $18E6C's two longs are an
 * index and a literal 1, where the four record pointers are the ones
 * that would drag a record layout along with them. */

/* $25AB8: `clr.l -(SP)`, `move.l A2,-(SP)`, `jsr 0x1b9cc.l`. Two, and
 * the record is the FIRST: the last push is the first parameter. */
static inline void sis_rom_1b9cc(struct sis_player_rec *rec, int32_t b)
{
    SIS_ROM_FN(0x1B9CCu, void (*)(struct sis_player_rec *, int32_t))(rec, b);
}

/* $25AC0: `move.l A2,-(SP)` then `jsr 0x1c014.l`. One argument. */
static inline void sis_rom_1c014(struct sis_player_rec *rec)
{
    SIS_ROM_FN(0x1C014u, void (*)(struct sis_player_rec *))(rec);
}

/* $12864: `move.l D0,-(SP)`, `move.l A0,-(SP)` then `jsr 0x264aa.l`.
 * TWO arguments, the record first because the last push is the first
 * parameter, and the second INVERTED: $1285C takes `seq` on "neither
 * player slot" and $1285E negates it, so the long is 1 for a record
 * that is NOT one of the two slots.
 *
 * THE RECORD TYPE IS THE ONE THIS PORT HAS DECLARED, not a restriction
 * the ROM makes: several record kinds reach the builder, and $1281C
 * only ever passes along what it was handed. */
static inline void sis_rom_264aa(struct sis_player_rec *rec, int32_t notslot)
{
    SIS_ROM_FN(0x264AAu,
               void (*)(struct sis_player_rec *, int32_t))(rec, notslot);
}

/* $18E94: `pea (-0xe,A6)` then `jsr 0x1b12a.l`. ONE argument, and it is
 * the ADDRESS of a FOURTEEN-byte record in the caller's frame, which is
 * what `link.w A6,#-$E` reserved. The caller fills in the first two
 * bytes and this fills in the rest, so the type must be the whole
 * record: declaring the argument as a pointer to the two bytes the
 * caller wrote lets this write twelve bytes past the end of it. */
static inline void sis_rom_1b12a(struct sis_mob *staged)
{
    SIS_ROM_FN(0x1B12Au, void (*)(struct sis_mob *))(staged);
}

/* $18EC2: `pea (-0xe,A6)` then the list entry's record pointer, then
 * `jsr 0x1a80a.l`. TWO arguments, THE RECORD FIRST because it was
 * pushed last, and the answer comes back in D0, which $18EC8 tests for
 * nonzero. */
static inline int32_t sis_rom_1a80a(struct sis_mob *rec, struct sis_mob *staged)
{
    return SIS_ROM_FN(0x1A80Au, int32_t (*)(struct sis_mob *,
                                           struct sis_mob *))(rec, staged);
}

#else /* !__m68k__ */

/* A HOST HAS NO ROM, so these are declared and not defined, and a host
 * test links its own. That is the right division rather than a
 * limitation: what $1281C does is $1281C's behavior, checked where
 * $1281C is checked, and a test of this routine should be able to say
 * "it called that, once, with this" without also running it.
 *
 * The board oracle is what checks the real composition: it plants the
 * call from the ROM's own snapshot so both runs enter the genuine
 * callees with identical state. */
void sis_rom_1b9cc(struct sis_player_rec *rec, int32_t b);
void sis_rom_1c014(struct sis_player_rec *rec);
void sis_rom_264aa(struct sis_player_rec *rec, int32_t notslot);
void sis_rom_1b12a(struct sis_mob *staged);
int32_t sis_rom_1a80a(struct sis_mob *rec, struct sis_mob *staged);

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
