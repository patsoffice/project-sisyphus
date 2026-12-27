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
#include "mobrec.h"      /* struct sis_drive_rec, for $132E0's */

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
 * IT ANSWERS 1 ON A WRITE AND 0 ON GIVING UP, AND $117B2 READS IT.
 * This was void, and the note here said nothing in the ROM read it; the
 * main loop's coin path does, through $158AC, which forwards whatever
 * comes back. $1185A is a `tst.l`, so the answer is taken as a long
 * even though $4C92 sets only the low byte: the high bits are
 * whatever the BIOS left, and passing the register back untouched is
 * the only way to reproduce that. */
static inline int32_t sis_rom_23c(int32_t sound)
{
    return SIS_ROM_FN(0x23Cu, int32_t (*)(int32_t))(sound);
}

/* THE FIVE $121B8 STILL REACHES. Its port closed twenty-two call
 * boundaries and opened these, which is the shape of substituting a
 * hub: every callee that was already ours stops being an entry patch
 * and these five become new ones.
 *
 * $12886 is the screen-edge correction, handed the record alone.
 * $29CCE is the walk over the $400A9C table. $160F6 takes the record
 * AND the ground long $1CC62 just answered, the only two-argument one
 * of the five. $18A1E is handed a HUD RECORD rather than a player
 * record, which is why its argument is spelled from sis_hudrec at the
 * call site. $1706C is the tail's last ROM call.
 *
 * All five discard their answers at the call site, so all five are
 * void here rather than guessing a return type from a register. */
static inline void sis_rom_12886(int32_t rec)
{
    SIS_ROM_FN(0x12886u, void (*)(int32_t))(rec);
}

static inline void sis_rom_29cce(int32_t rec)
{
    SIS_ROM_FN(0x29CCEu, void (*)(int32_t))(rec);
}

static inline void sis_rom_160f6(int32_t rec, int32_t ground)
{
    SIS_ROM_FN(0x160F6u, void (*)(int32_t, int32_t))(rec, ground);
}

static inline void sis_rom_18a1e(int32_t hud)
{
    SIS_ROM_FN(0x18A1Eu, void (*)(int32_t))(hud);
}

static inline void sis_rom_1706c(int32_t rec)
{
    SIS_ROM_FN(0x1706Cu, void (*)(int32_t))(rec);
}

/* $1B4, the BIOS high score insert, which $11AD8 calls once per entry.
 * It lands at $428E: for a rank under ten it packs the record's long
 * score into three bytes, folds its three initials into a base-40 word
 * (upper-cased, with a space going to zero and anything past 'Z' taken
 * down by $15), shifts the table down five bytes from rank times five,
 * and stores the five there. It asks $5236 to commit at ranks under 4
 * and again under 2.
 *
 * IT ANSWERS, AND $11AD8 IGNORES THE ANSWER: -1 for a rank of ten or
 * more, -2 when the packed score was nonzero, 0 otherwise. Void here,
 * like the call site treats it. */
static inline void sis_rom_1b4(int32_t rank, uint32_t rec)
{
    SIS_ROM_FN(0x1B4u, void (*)(int32_t, uint32_t))(rank, rec);
}

/* $16F6C and $1A41E, the two $1A236 runs after taking the screen down.
 * Both take nothing and answer nothing.
 *
 * $16F6C, 216 bytes, is the level build: three sites call it and it is
 * where the per-level access words at $239A0 and $239AC are stored into
 * sis_access_idx_arg and sis_access_fixed_arg, which is why $1A236 sets
 * those two cells BEFORE calling it rather than after.
 *
 * $1A41E, 38 bytes, is the shortest routine on the frontier and the
 * only caller of it is $1A236. */
static inline void sis_rom_16f6c(void)
{
    SIS_ROM_FN(0x16F6Cu, void (*)(void))();
}

static inline void sis_rom_1a41e(void)
{
    SIS_ROM_FN(0x1A41Eu, void (*)(void))();
}

/* $1A444, THE TERRAIN BUILD $16EC6 HANDS OFF TO, and the whole reason
 * $16EC6 publishes sis_tsearch_bounds[0] first: $1A470 reads that cell
 * to compute the far end of the search. 548 bytes and on the frontier.
 *
 * $2FFB8 AND $2FF28 ARE THE BANK WINDOW, and neither is a routine in
 * any ordinary sense. $2FFB8 reads the word at $80080 + (n << 5), which
 * is a slapstic address rather than data, and $2FF28 copies $87A28 to
 * $87A48 whatever it is handed - it RETURNS its argument untouched, so
 * the value $16F0A takes the trouble to push one call behind reaches
 * nothing that reads it. Both answers are discarded at the call site.
 *
 * THEY ARE DECLARED HERE RATHER THAN PORTED because a read in that
 * window is the hardware's interface and not arithmetic: writing
 * `at_u16(0x80080u + (n << 5))` in our own image would be an identical
 * bus cycle, but the $2FFxx family is the one place where Atari's own
 * code is the specification of a ritual, and it stays whole. */
/* $15DB6, which $182BA runs before either of its arms and whatever
 * they do. One record long. 1136 bytes and nineteen entries of its
 * own, so it stays Atari's for now. */
static inline void sis_rom_15db6(int32_t rec)
{
    SIS_ROM_FN(0x15DB6u, void (*)(int32_t))(rec);
}

/* $1AD54, which $1A444 calls once per strip record per band: the
 * record address, the band's row and column origins, the band height,
 * and the bit the run stream gave this record. Five longs, all read as
 * words below. */
static inline void sis_rom_1ad54(int32_t rec, int32_t row, int32_t col,
                                 int32_t height, int32_t arm)
{
    SIS_ROM_FN(0x1AD54u, void (*)(int32_t, int32_t, int32_t, int32_t,
                                  int32_t))(rec, row, col, height, arm);
}

/* $13EE6, $189E2 and $17230, the three of $10FCE's eleven calls that
 * are Atari's still. None takes an argument. */
static inline void sis_rom_13ee6(void)
{
    SIS_ROM_FN(0x13EE6u, void (*)(void))();
}

static inline void sis_rom_189e2(void)
{
    SIS_ROM_FN(0x189E2u, void (*)(void))();
}

static inline void sis_rom_17230(void)
{
    SIS_ROM_FN(0x17230u, void (*)(void))();
}

/* $1BBAA, which $251DE runs before its walk. 222 bytes, no
 * arguments. */
static inline void sis_rom_1bbaa(void)
{
    SIS_ROM_FN(0x1BBAAu, void (*)(void))();
}

/* $26D8A, the scroll service, which $28788 reaches on one arm only:
 * $287D8 needs sis_ram_006 + 2 nonzero, sis_ram_006 + 4 at 2 or more,
 * and sis_slip at exactly 1. No arguments. */
static inline void sis_rom_26d8a(void)
{
    SIS_ROM_FN(0x26D8Au, void (*)(void))();
}

/* $28972, the ninth of $28788's unconditional per-frame calls and the
 * last before the watchdog kick. No arguments. */
static inline void sis_rom_28972(void)
{
    SIS_ROM_FN(0x28972u, void (*)(void))();
}

/* $18DCA, the attract advance, which $28788 runs on the display-build
 * arm just before $26F3E. Its own port is in old-ports/ until it is
 * rewritten, so this entry is what keeps the arm whole. No arguments. */
static inline void sis_rom_18dca(void)
{
    SIS_ROM_FN(0x18DCAu, void (*)(void))();
}

/* $2822E, which $251DE calls when a slot's clock has passed 400. No
 * arguments. */
static inline void sis_rom_2822e(void)
{
    SIS_ROM_FN(0x2822Eu, void (*)(void))();
}

/* $253EC, which $251DE runs on every live slot before deciding what to
 * do with it. One record long. */
static inline void sis_rom_253ec(int32_t rec)
{
    SIS_ROM_FN(0x253ECu, void (*)(int32_t))(rec);
}

/* $1605C, the mode dispatcher $15E24 runs once it has written the
 * mode and the speed. 82 bytes, one record long. */
static inline void sis_rom_1605c(int32_t rec)
{
    SIS_ROM_FN(0x1605Cu, void (*)(int32_t))(rec);
}

/* $286B0, THE STRING PRINTER, and the one of $11FF8's callees that is
 * still Atari's. Four arguments: a POINTER TO A POINTER at +$4, which
 * $286C6 dereferences before copying the string it names; a column and
 * a row, each pushed as a long and read as a byte; and a mode word.
 * It copies into sis_printdesc's own buffer and asks the word blitter,
 * so the port's one call site passes SIS_HIROLLER_ADDR rather than
 * the string's address. */
static inline void sis_rom_286b0(uint32_t table, int32_t col, int32_t row,
                                 int32_t mode)
{
    SIS_ROM_FN(0x286B0u,
               void (*)(uint32_t, int32_t, int32_t, int32_t))(table, col, row,
                                                              mode);
}

/* $117B2'S THREE REMAINING CALLEES. $1464A is the cold boot, 2158
 * bytes and sixteen new entries of its own; $11452 arms the state
 * machine; $1101E is the machine itself, the largest routine on this
 * boundary. All three are called once a pass or once at boot and none
 * takes an argument.
 *
 * THE OTHER FIVE ARE OURS ALREADY, which is what made the loop worth
 * taking: $100E0, $13A98, $158AC, $26F3E and $28DEA are all ports, so
 * the body reaches them as ordinary C calls. */
static inline void sis_rom_1464a(void)
{
    SIS_ROM_FN(0x1464Au, void (*)(void))();
}

static inline void sis_rom_11452(void)
{
    SIS_ROM_FN(0x11452u, void (*)(void))();
}

static inline void sis_rom_1101e(void)
{
    SIS_ROM_FN(0x1101Eu, void (*)(void))();
}

static inline void sis_rom_2ffb8(int32_t bank)
{
    SIS_ROM_FN(0x2FFB8u, void (*)(int32_t))(bank);
}

static inline void sis_rom_2ff28(int32_t bank)
{
    SIS_ROM_FN(0x2FF28u, void (*)(int32_t))(bank);
}

/* $21E, the BIOS entry $28C7E calls once per alpha cell. It lands at
 * $383A, which reads a LONG index at +4 and a WORD value at +$A - the
 * low half of a long slot - and stores the word at $A03000 plus twice
 * the index. Four instructions and no bound of any kind.
 *
 * BOTH ARGUMENTS ARE PUSHED AS LONGS, which is what the call site does
 * ($28C8A's `clr.l` and $28C90's `move.l`) and what $383A's two offsets
 * agree with. The value's high word is pushed and never read. */
static inline void sis_rom_21e(int32_t index, int32_t value)
{
    SIS_ROM_FN(0x21Eu, void (*)(int32_t, int32_t))(index, value);
}

/* $14E, the BIOS entry $28580 calls before it writes its four
 * descriptor pointers. It lands at $31D0, which zeroes the blitter's
 * workspace from $401F00 to $401F42 and then every word of the alpha
 * layer, $A03000 to $A03F00.
 *
 * NO ARGUMENTS AND NO ANSWER, which the call site agrees with: $28580
 * pushes nothing and reads nothing back, and the next instruction is a
 * `move.l` of a literal. */
static inline void sis_rom_14e(void)
{
    SIS_ROM_FN(0x14Eu, void (*)(void))();
}

/* $160D4, the stun entry, reached from $1BC88 when a collision stuns a
 * non-player. Two stores and a call: the mode, $15D10, and $70000 into
 * +$68.
 *
 * IT STAYS A ROM CALL FOR A REASON RECORDED IN project-sisyphus-wa3p.
 * $15D10, which it calls, writes D6 to the record's path cursor whether
 * or not the loop ever set D6, so an empty or distant path stores the
 * CALLER's register. C cannot reproduce that, and guessing a value
 * would be inventing behavior Atari did not write. Until the board says
 * whether either case is reachable, this entry and $15D10 stay on the
 * frontier.
 *
 * ONE RECORD PUSHED BARE, which may be a slot or a marble record: every
 * field it touches is at an offset both types agree on. */
static inline void sis_rom_160d4(int32_t rec)
{
    SIS_ROM_FN(0x160D4u, void (*)(int32_t))(rec);
}

/* $158F6'S FOUR REMAINING CALLEES, each a bare record push like the
 * one above and each on the frontier in its own right.
 *
 * $253BC is the common head; $182BA is the mover, 400 bytes, and
 * $121B8 the shell, which closes twenty entries and is the largest
 * thing $158F6 reaches. The fourth, $25FC2, is NOT HERE: it is
 * sis_anim_step in anim.c already, and `make audit` is what insists on
 * the difference, rightly, since a declaration for a routine in our
 * own image describes a jump out through the entry patch and back. NONE OF THEM IS ENTERED IN
 * ATTRACT THROUGH A LIVE MARBLE until frame 2032, which is what the
 * $158CC and $158F6 rows measured from either side.
 *
 * WHETHER THE RECORD IS A SLOT OR A MARBLE depends on the caller, as
 * it does for $160D4: $253BC and $182BA are reached from the player
 * walk too. An int32_t rather than a typed pointer for that reason,
 * and because that is what the push is. */
static inline void sis_rom_253bc(int32_t rec)
{
    SIS_ROM_FN(0x253BCu, void (*)(int32_t))(rec);
}

/* $12D6E, THE FIRST-FREE DRIVE RECORD SCAN. No arguments, and it
 * answers the RECORD'S ADDRESS in D0 or -1 when all 25 are busy, which
 * is why the sentinel is compared as a long rather than tested for
 * sign: an address and a failure share the register.
 *
 * IT IS SMALL AND IT HAS ITS OWN DIFFERENTIAL, so it is a candidate in
 * its own right rather than a permanent frontier entry; porting it
 * would turn $12D46's one new entry into none. Left here because
 * $12D46 is what was asked for. */
/* $180BE: fills sis_effortpair for a single-slot game. No arguments and
 * no answer: the pair in work RAM is the whole of its effect. */
static inline void sis_rom_180be(void)
{
    SIS_ROM_FN(0x180BEu, void (*)(void))();
}

/* $17346: the third thing a band crossing tells, two longs and no
 * answer. Its own differential is tests/phosphor/diff_17346.rhai. */
static inline void sis_rom_17346(int32_t from, int32_t to)
{
    SIS_ROM_FN(0x17346u, void (*)(int32_t, int32_t))(from, to);
}

/* $286EE: format the word at the first argument and place it, with the
 * second argument picking where. $28A96 is the only caller we have and
 * every one of its three calls hands over a timer, so that is the type
 * here rather than a bare word pointer; the routine reads the word at
 * the front of it, which is the seconds. */
static inline void sis_rom_286ee(struct sis_timer *t, int32_t slot)
{
    SIS_ROM_FN(0x286EEu, void (*)(struct sis_timer *, int32_t))(t, slot);
}

/* $132E0, ADVANCE A DRIVE RECORD'S FRAME CURSOR AND SAY WHETHER THE
 * SEQUENCE IS SPENT. $131FE and $1328A push ONE long, the record, and
 * pop with `addq.l #0x8,SP` across the pair of calls they make with
 * $13334, which is the arity cross-check.
 *
 * THE ANSWER IS A FULL LONG. $1332C moves a byte into D0 and then
 * `ext.w`/`ext.l` widens it, so the `tst.l D0` both callers do tests a
 * value this routine wrote rather than a leftover high half.
 *
 * ONE STEP OR TWO, on draw_as: $132E4 advances by a long and $132EE
 * adds a second for any nonzero draw_as, which is how a record drawn
 * through the single-record pair walks its list twice as fast. On
 * reaching the $FFFFFFFF the cursor is reloaded from anim_a in mode 2
 * and anim_b otherwise, and the answer is 1 only when delay was already
 * zero or its last count has just run out. */
static inline int32_t sis_rom_132e0(struct sis_drive_rec *rec)
{
    return SIS_ROM_FN(0x132E0u, int32_t (*)(struct sis_drive_rec *))(rec);
}

/* $1216A, AN ABSOLUTE VALUE ON A LONG: `move.l $4(SP),D0`, `bpl`,
 * `neg.l`. $1CF54 is its only call site in the ROM, measuring a fall
 * against a threshold, so like $1B5A6 and $1B5B4 it is declared here
 * rather than ported with its caller and our $1CD00 makes the `jsr`
 * Atari's did. cpuops.h's absl_l is the same arithmetic inline. */
static inline int32_t sis_rom_1216a(int32_t v)
{
    return SIS_ROM_FN(0x1216Au, int32_t (*)(int32_t))(v);
}

/* $1B5A6 AND $1B5B4, AN ABSOLUTE VALUE AND A NEGATIVE ABSOLUTE VALUE.
 * One long each at $4(SP), answered in D0: $1B5A6 is `tst.l`, `bge`,
 * `neg.l` and $1B5B4 is the same with `ble`, so each forces a sign
 * rather than reversing one and $80000000 stays itself in both.
 *
 * THEY ARE $1B5C2's ALONE, six call sites between them and no other
 * caller in the ROM, so they are declared here rather than ported with
 * it: our $1B5C2 makes exactly the `jsr` Atari's did and costs what it
 * cost. cpuops.h's absl_l is the same arithmetic inline, and swapping
 * to it is a separate change with a cycle count to measure. */
static inline int32_t sis_rom_1b5a6(int32_t v)
{
    return SIS_ROM_FN(0x1B5A6u, int32_t (*)(int32_t))(v);
}

static inline int32_t sis_rom_1b5b4(int32_t v)
{
    return SIS_ROM_FN(0x1B5B4u, int32_t (*)(int32_t))(v);
}

static inline int32_t sis_rom_12d6e(void)
{
    return SIS_ROM_FN(0x12D6Eu, int32_t (*)(void))();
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
int32_t sis_rom_23c(int32_t sound);
void sis_rom_14e(void);
void sis_rom_21e(int32_t index, int32_t value);
void sis_rom_1b4(int32_t rank, uint32_t rec);
void sis_rom_16f6c(void);
void sis_rom_1ad54(int32_t rec, int32_t row, int32_t col, int32_t height,
                   int32_t arm);
void sis_rom_13ee6(void);
void sis_rom_189e2(void);
void sis_rom_17230(void);
void sis_rom_1bbaa(void);
void sis_rom_18dca(void);
void sis_rom_26d8a(void);
void sis_rom_28972(void);
void sis_rom_2822e(void);
void sis_rom_253ec(int32_t rec);
void sis_rom_1605c(int32_t rec);
void sis_rom_15db6(int32_t rec);
void sis_rom_286b0(uint32_t table, int32_t col, int32_t row,
                   int32_t mode);
void sis_rom_1464a(void);
void sis_rom_11452(void);
void sis_rom_1101e(void);
void sis_rom_2ffb8(int32_t bank);
void sis_rom_12886(int32_t rec);
void sis_rom_29cce(int32_t rec);
void sis_rom_160f6(int32_t rec, int32_t ground);
void sis_rom_18a1e(int32_t hud);
void sis_rom_1706c(int32_t rec);
void sis_rom_2ff28(int32_t bank);
void sis_rom_1a41e(void);
void sis_rom_160d4(int32_t rec);
void sis_rom_253bc(int32_t rec);
void sis_rom_180be(void);
void sis_rom_17346(int32_t from, int32_t to);
void sis_rom_286ee(struct sis_timer *t, int32_t slot);
int32_t sis_rom_132e0(struct sis_drive_rec *rec);
int32_t sis_rom_1216a(int32_t v);
int32_t sis_rom_1b5a6(int32_t v);
int32_t sis_rom_1b5b4(int32_t v);
int32_t sis_rom_12d6e(void);
struct sis_marble_rec;
struct sis_actor_rec;
struct sis_mini_rec;
struct sis_player_rec;
struct sis_actor_spawn;
struct sis_timer;

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
