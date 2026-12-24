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

#include "records.h"

#ifdef __m68k__

/* The ROM is at its own addresses on the board, so the call is direct.
 * `static inline` rather than exported functions on purpose: these are
 * not ports of the routines they reach, and an exported `sis_1bab2`
 * would be counted by tools/coverage.py as a port of $1BAB2 that does
 * not exist. Nothing here should move the port count. */
#define SIS_ROM_FN(addr, type) ((type)(uintptr_t)(addr))

/* $1BAE4 and $1BAFC: `jsr` with NOTHING pushed, either of them. Both
 * work entirely through the cells sis_query_point publishes, which is what
 * those cells are for: $1BB50 reads sis_pub_x and sis_pub_y and writes
 * the tile and sub-tile pairs, and $1CABA reads the tile pair and
 * rebuilds the eight heights. Zero arity is the whole interface. */
static inline void sis_rom_1bb50(void)
{
    SIS_ROM_FN(0x1BB50u, void (*)(void))();
}

static inline void sis_rom_1caba(void)
{
    SIS_ROM_FN(0x1CABAu, void (*)(void))();
}

/* $25A50: `clr.l -(SP)` then `jsr 0x1cc62.l`, and $25A56 stores D0
 * into the record's ground, so this one ANSWERS. */
static inline uint32_t sis_rom_1cc62(int32_t a)
{
    return SIS_ROM_FN(0x1CC62u, uint32_t (*)(int32_t))(a);
}

/* $25AAE: `move.l A2,-(SP)` then `jsr 0x25b40.l`. ONE argument, which
 * is the correction that matters here: the old port passed this one
 * the two windrose tables as well, and the ROM passes neither. */
static inline void sis_rom_25b40(struct sis_player_rec *rec)
{
    SIS_ROM_FN(0x25B40u, void (*)(struct sis_player_rec *))(rec);
}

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

/* $25AC8: `move.l A2,-(SP)` then `jsr 0x1281c.l`. ONE argument. The
 * old port called this with three, adding a `s < 2` flag and the
 * address of a sight table it assembled itself; the ROM reads whatever
 * it needs from its own globals. */
static inline void sis_rom_1281c(struct sis_player_rec *rec)
{
    SIS_ROM_FN(0x1281Cu, void (*)(struct sis_player_rec *))(rec);
}

/* $25ADC: `move.l D0,-(SP)` with the record's index, `pea (0x1).w`,
 * then `jsr 0x18e6c.l`. TWO arguments, and the 1 is the first because
 * it was pushed last. The old port passed four, adding the object and
 * display lists that the routine reaches on its own. */
static inline void sis_rom_18e6c(int32_t a, int32_t b)
{
    SIS_ROM_FN(0x18E6Cu, void (*)(int32_t, int32_t))(a, b);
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
void sis_rom_1bb50(void);
void sis_rom_1caba(void);
uint32_t sis_rom_1cc62(int32_t a);
void sis_rom_25b40(struct sis_player_rec *rec);
void sis_rom_1b9cc(struct sis_player_rec *rec, int32_t b);
void sis_rom_1c014(struct sis_player_rec *rec);
void sis_rom_1281c(struct sis_player_rec *rec);
void sis_rom_18e6c(int32_t a, int32_t b);

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
