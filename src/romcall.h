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
#include "mobrec.h"      /* struct sis_drive_rec, for $12896's */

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

/* $264AA HAS GONE THE SAME WAY, and it is the first of these to go
 * because the routine itself was substituted rather than because its
 * argument stopped being a problem. sis_gate calls sis_sight directly
 * now; `make audit` is what insists on it, and rightly, since a ROM-call
 * declaration for a routine in our own image describes a jump through
 * the entry patch and back.
 *
 * WHAT IT RECORDED AND IS WORTH KEEPING: $12864 pushes `move.l D0,-(SP)`
 * then `move.l A0,-(SP)`, so the record is the first parameter, and the
 * second is INVERTED relative to the test that produces it: $1285C takes
 * `seq` on "neither player slot" and $1285E negates it. That inversion
 * is in sight.c now, where the call is. */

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
/* $158AC, the gated sound request. A LONG IS PUSHED, not a byte: every
 * call site spells it `pea (0xNN).l`, and the routine's own read is
 * `move.b (0x7,SP)` off that long, so the argument is int32_t here and
 * the ROM narrows it. It returns a value that $25BAE discards at all
 * three of its call sites, which is why this is declared void. */
static inline void sis_rom_158ac(int32_t sound)
{
    SIS_ROM_FN(0x158ACu, void (*)(int32_t))(sound);
}

/* $12896, THE SCRIPT INTERPRETER, and not merely "the call at the foot of
 * $13966's walk", which was all that was known when this was written. It
 * spans $12896-$12D45, 1162 bytes, and a write-watch on record 0's
 * script_pc at $400AD2 catches it walking that cursor two bytes at a
 * time from $128A4 and branching to it from $12900, $12914, $1293C,
 * $12ABA, $12B9E, $12C22 and $12C98: an opcode dispatcher over the
 * scripts in scriptdata.h. $13966 plants a cursor and then calls this to
 * run it, which is why the two always appear together.
 *
 * ONE ARGUMENT, the drive record itself: $13A7C pushes A3, the cursor the
 * walk is holding, and $13A84 pops eight bytes for this and the sound
 * push together. Nothing is returned. */
static inline void sis_rom_12896(struct sis_drive_rec *rec)
{
    SIS_ROM_FN(0x12896u, void (*)(struct sis_drive_rec *))(rec);
}


/* $26F3E and $28DEA, both `jsr` with nothing pushed and nothing read
 * off the frame: $26F3E is 4,818 bytes and $28CA6 calls it twice in a
 * row with only a heartbeat bump between, $28DEA once at the end. */
static inline void sis_rom_26f3e(void)
{
    SIS_ROM_FN(0x26F3Eu, void (*)(void))();
}

static inline void sis_rom_28dea(void)
{
    SIS_ROM_FN(0x28DEAu, void (*)(void))();
}

/* $13A98, THE BOUNDED RANDOM. One long argument, the exclusive bound,
 * and a word answer below it, off the LFSR at $4003A6. $18CD2 calls it
 * four or five times an object. */
static inline int16_t sis_rom_13a98(int32_t bound)
{
    return SIS_ROM_FN(0x13A98u, int16_t (*)(int32_t))(bound);
}

/* $26CFA, THE SCENE CLEAR. No arguments. $18CD2 calls it for a kind
 * byte of $FF and for no other value. */
static inline void sis_rom_26cfa(void)
{
    SIS_ROM_FN(0x26CFAu, void (*)(void))();
}

/* $19E42. One argument, a record. $19A40 calls it on every record it
 * places, before the display list is told about it. It is the routine
 * that hands $264AA a mode 3 record. */
static inline void sis_rom_19e42(struct sis_bird_rec *rec)
{
    SIS_ROM_FN(0x19E42u, void (*)(struct sis_bird_rec *))(rec);
}

/* $18F46. Two longs, a type and an index, each read as a byte: the
 * display list's REMOVE, where $18E6C is its add. $186AC calls it for
 * every type $29 record that had detached. */
static inline void sis_rom_18f46(int32_t type, int32_t index)
{
    SIS_ROM_FN(0x18F46u, void (*)(int32_t, int32_t))(type, index);
}

/* $1599A. NO ARGUMENTS, AND THE ANSWER IS AN ADDRESS: it walks the two
 * entries of sis_extab_t2 and returns the address of a marble record
 * whose status byte is zero, or -1 when both are live. It returns the
 * LAST free one rather than the first, because $159AE overwrites the
 * answer on every match instead of breaking. */
static inline uint32_t sis_rom_1599a(void)
{
    return SIS_ROM_FN(0x1599Au, uint32_t (*)(void))();
}

/* $159D8. One long, the spawn entry: a predicate, zero meaning the
 * entry may fire. */
static inline int32_t sis_rom_159d8(const uint8_t *entry)
{
    return SIS_ROM_FN(0x159D8u, int32_t (*)(const uint8_t *))(entry);
}

/* $15148. One actor record. $14966 calls it from three places, and
 * which of the three it was is not visible to it: all three are a bare
 * `jsr` with the record pushed. */
struct sis_actor_rec;
static inline void sis_rom_15148(struct sis_actor_rec *rec)
{
    SIS_ROM_FN(0x15148u, void (*)(struct sis_actor_rec *))(rec);
}

/* $15884. No arguments and nothing read back: $260F6 is a bare `jsr`
 * between a stage test and a sub-op call. */
static inline void sis_rom_15884(void)
{
    SIS_ROM_FN(0x15884u, void (*)(void))();
}

/* $15BD0. A marble record and two more longs. $15A12 calls it with 0
 * and 1 for a record whose bound the move crossed. */
static inline void sis_rom_15bd0(struct sis_marble_rec *rec, int32_t a,
                                 int32_t b)
{
    SIS_ROM_FN(0x15BD0u,
               void (*)(struct sis_marble_rec *, int32_t, int32_t))(rec, a, b);
}

/* $177F8 HAS GONE THE SAME WAY, and for the same reason `make audit`
 * gave for $264AA: it is substituted, so a ROM-call declaration for it
 * describes a jump out to the entry patch and back into our own image.
 * It is sis_height in heightfield.c, beside sis_refill_grid, which reads
 * the same four tables.
 *
 * WHAT IT RECORDED: $26996 pushes `pea ($2).w`, then the column, then
 * the row, so the row is the first parameter; $26938 stores the answer
 * with `move.w`, so it is a word. Both facts are in sight.c now, where
 * the calls are. */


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
void sis_rom_158ac(int32_t sound);
void sis_rom_12896(struct sis_drive_rec *rec);
void sis_rom_26f3e(void);
void sis_rom_28dea(void);
int16_t sis_rom_13a98(int32_t bound);
void sis_rom_26cfa(void);
void sis_rom_19e42(struct sis_bird_rec *rec);
void sis_rom_18f46(int32_t type, int32_t index);
struct sis_marble_rec;
uint32_t sis_rom_1599a(void);
void sis_rom_15884(void);
struct sis_actor_rec;
void sis_rom_15148(struct sis_actor_rec *rec);
int32_t sis_rom_159d8(const uint8_t *entry);
void sis_rom_15bd0(struct sis_marble_rec *rec, int32_t a, int32_t b);

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
