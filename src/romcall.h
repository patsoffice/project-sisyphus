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
 * that would drag a record layout along with them.
 *
 * $1C014 HAS GONE TOO, and it is the counter-example to that last
 * sentence: its one argument IS a record pointer, and it went anyway
 * because the record was already declared. sis_player_rec had rose[3][8]
 * and rose_phase before the port existed, so there was no layout left to
 * drag. It is sis_orient in orient.c now. */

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

/* $25922 and $259A6, both `move.l A2,-(SP)` then `jsr`: ONE argument
 * each, the record, and neither answer is read. $2591A's own epilogue is
 * the cross-check this file asks for - `lea (0x1c,SP),SP` pops 28, and
 * its seven pushes are one long apiece except $1B9CC's two, so any other
 * arity here breaks that sum.
 *
 * $262B2 IS THE SEARCH AND $2591A READS ITS ANSWER THROUGH THE MAP, not
 * through a return value: it writes sis_respawn_x, sis_respawn_y and
 * sis_respawn_attr, and the next three statements in sis_rsetup read
 * them back. IT IS sis_rfind NOW, in setup.c, so the boundary it used
 * to be is gone; the two below are the ones it brought in, being what
 * the search itself calls.
 *
 * $13966 IS THE REQUESTER and is called last, after everything this
 * routine sets. It reads sis_level and gates on 4, so it is a
 * level-dependent tail rather than part of the placement. */
/* $2637A, THE NEAREST-POINT SEARCH, and sis_rfind's first call. One
 * argument, a player record: $26382 is `movea.l (0x8,A6),A2` under a
 * link. It walks the same sis_respawntab list FORWARDS, keeps the
 * nearest entry whose attr matches the record's respawn_group, and
 * answers through the same three map cells, so this is void for the
 * reason $262B2's shim was. */
static inline void sis_rom_2637a(struct sis_player_rec *rec)
{
    SIS_ROM_FN(0x2637Au, void (*)(struct sis_player_rec *))(rec);
}

/* $17CB8, THE PROXIMITY SCAN. FOUR LONGS, and the call site is what
 * says so: $2632C pushes `pea (0x180).w`, then the y and the x each
 * sign-extended to a long, then the record, and $26346 pops sixteen.
 * The pushes are in reverse, so the record is the first argument.
 *
 * IT ANSWERS A LONG and the caller branches on all of it: $26344 is
 * `tst.l D0`, not a `tst.b`, so a port that narrowed this to a byte
 * would agree with the ROM only while the high bytes stayed clear. The
 * memmap's note on sis_prox_idx reads the return as WHICH array was
 * hit, the index being the only way to learn which entry. */
static inline int32_t sis_rom_17cb8(struct sis_player_rec *rec, int32_t x,
                                    int32_t y, int32_t radius)
{
    return SIS_ROM_FN(0x17CB8u,
                      int32_t (*)(struct sis_player_rec *, int32_t, int32_t,
                                  int32_t))(rec, x, y, radius);
}

static inline void sis_rom_13966(struct sis_player_rec *rec)
{
    SIS_ROM_FN(0x13966u, void (*)(struct sis_player_rec *))(rec);
}

/* $158AC, the gated sound request. A LONG IS PUSHED, not a byte: every
 * call site spells it `pea (0xNN).l`, and the routine's own read is
 * `move.b (0x7,SP)` off that long, so the argument is int32_t here and
 * the ROM narrows it. It returns a value that $25BAE discards at all
 * three of its call sites, which is why this is declared void. */
static inline void sis_rom_158ac(int32_t sound)
{
    SIS_ROM_FN(0x158ACu, void (*)(int32_t))(sound);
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
void sis_rom_264aa(struct sis_player_rec *rec, int32_t notslot);
void sis_rom_2637a(struct sis_player_rec *rec);
int32_t sis_rom_17cb8(struct sis_player_rec *rec, int32_t x, int32_t y,
                      int32_t radius);
void sis_rom_13966(struct sis_player_rec *rec);
void sis_rom_158ac(int32_t sound);

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
