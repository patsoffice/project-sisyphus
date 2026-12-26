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
/* $23C, THE SOUND LATCH ITSELF, and the one call on this boundary that
 * is not waiting for a port: it is a thunk to $4C6E, which masks
 * interrupts with `move #$2500,SR`, tests bit 7 of $F60001 for the
 * driver's readiness and writes the word to $FE0000, retrying while the
 * busy bit stays set. Two of those three are privileged and none is
 * expressible in C, so $158AC's port calls through here rather than
 * reaching the hardware.
 *
 * A LONG IS PUSHED AND THE WORD IS READ. $4C76 is `move.w (0x6,SP),D0`,
 * the low half of the pushed long, so a cue above $FF would reach the
 * driver as a word and $158AC's byte read is the only narrowing.
 *
 * IT ANSWERS 1 ON A WRITE AND 0 ON GIVING UP, which nothing in the ROM
 * reads, so this is void like the routine it used to stand beside. */
static inline void sis_rom_23c(int32_t sound)
{
    SIS_ROM_FN(0x23Cu, void (*)(int32_t))(sound);
}

/* $1D06A AND $26B66, THE TWO $13334 ENTERS AND THIS PORT DOES NOT.
 *
 * $1D06A is 182 bytes over eight tables at $24C7A and up, writing three
 * words per step into $40076E; $26B66 is the sound queue's push. Both
 * are `jsr` with one long pushed and nothing read off the frame, and
 * both are reached only from the two arms $13334 takes on a flavor 6 and
 * a flavor 3 record.
 *
 * NEITHER IS WORTH INLINING INTO THIS PORT and the board oracle is why:
 * check-effects plants the call from the ROM's own snapshot, so both
 * runs enter the genuine routines with identical state and every write
 * they make is compared. A host test cannot see that, which is what
 * these two are for and all they are for. */
static inline void sis_rom_1d06a(int32_t n)
{
    SIS_ROM_FN(0x1D06Au, void (*)(int32_t))(n);
}

static inline void sis_rom_26b66(int32_t cue)
{
    SIS_ROM_FN(0x26B66u, void (*)(int32_t))(cue);
}

/* $26F3E and $28DEA, both `jsr` with nothing pushed and nothing read
 * off the frame: $26F3E is 4,818 bytes and $28CA6 calls it twice in a
 * row with only a heartbeat bump between, $28DEA once at the end. */
static inline void sis_rom_26f3e(void)
{
    SIS_ROM_FN(0x26F3Eu, void (*)(void))();
}

/* THE T789 MOVEMENT FAMILY'S REMAINING ROM ROUTINES. All three of
 * $194BA's arms are now ours, in mini.c, and what is left here is
 * what those arms call: the second heading search and the two routines
 * both searches turn around. Each takes one mini record pushed bare. */
struct sis_mini_rec;

/* THE ACTOR STATE MACHINE'S REMAINING ROM CALLEES. $15148 is ours, in
 * actor.c, and these four are what its arms still reach. Each takes one
 * actor record pushed bare, except where the comment says otherwise. */
struct sis_actor_rec;

/* $15460, THE TAIL EVERY ARM RUNS. All seven end with it and three of
 * them run nothing else, so it is the first thing to take after this. */
static inline void sis_rom_15460(struct sis_actor_rec *rec)
{
    SIS_ROM_FN(0x15460u, void (*)(struct sis_actor_rec *))(rec);
}

struct sis_player_rec;

/* $15FE6, WHICH ORDERS TWO PLAYERS. It answers 1 when `b` is ahead of
 * `a`: lower region if the two differ, and otherwise a smaller sum of
 * the two cell coordinates. $15670's tie-break is the only caller, and
 * the same comparison is written out again at $15794 where nothing can
 * read it.
 *
 * IT ANSWERS A FULL LONG, which is worth saying because the caller tests
 * one: $16050 sign-extends the byte twice over before $16054 moves it
 * to D0, so the `tst.l` at $15782 is reading the answer and not a
 * leftover half. */
struct sis_actor_spawn;

/* $14BCE, THE FREE ACTOR RECORD, and $14C0C, WHICH ASKS WHETHER A LIST
 * ENTRY IS ALREADY OUT. Both are $15670-sized leaves of $14C46 and both
 * walk the four actor records; $14BCE reaches them through a ROM table
 * of four addresses at $1F006 rather than the array base, which is the
 * one thing that keeps it from being three lines here.
 *
 * $14BCE ANSWERS THE LAST FREE RECORD, not the first: $14BE4 overwrites
 * its answer on every iteration rather than breaking out, so a call with
 * all four free returns record 3. It answers -1 when none is. */
static inline sis_ptr sis_rom_14bce(void)
{
    return SIS_ROM_FN(0x14BCEu, sis_ptr (*)(void))();
}

static inline int32_t sis_rom_14c0c(const struct sis_actor_spawn *entry)
{
    return SIS_ROM_FN(0x14C0Cu,
                      int32_t (*)(const struct sis_actor_spawn *))(entry);
}

static inline int32_t sis_rom_15fe6(struct sis_player_rec *a,
                                    struct sis_player_rec *b)
{
    return SIS_ROM_FN(0x15FE6u,
                      int32_t (*)(struct sis_player_rec *,
                                  struct sis_player_rec *))(a, b);
}

struct sis_player_rec;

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
void sis_rom_23c(int32_t sound);
void sis_rom_1d06a(int32_t n);
void sis_rom_26b66(int32_t cue);
void sis_rom_26f3e(void);
struct sis_marble_rec;
struct sis_actor_rec;
void sis_rom_15460(struct sis_actor_rec *rec);
struct sis_mini_rec;
struct sis_player_rec;
int32_t sis_rom_15fe6(struct sis_player_rec *a, struct sis_player_rec *b);
struct sis_actor_spawn;
sis_ptr sis_rom_14bce(void);
int32_t sis_rom_14c0c(const struct sis_actor_spawn *entry);

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
