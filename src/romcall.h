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

/* THE FOUR $121B8 STILL REACHES. Its port closed twenty-two call
 * boundaries and opened five, which is the shape of substituting a
 * hub: every callee that was already ours stops being an entry patch
 * and those become new ones. $29CCE has since left the list, and
 * sis_rom_2648c below is what porting it opened.
 *
 * $12886 is the screen-edge correction, handed the record alone.
 * $160F6 takes the record AND the ground long $1CC62 just answered,
 * the only two-argument one. $18A1E is handed a HUD RECORD rather than
 * a player record, which is why its argument is spelled from
 * sis_hudrec at the call site. $1706C is the tail's last ROM call.
 *
 * All four discard their answers at the call site, so all four are
 * void here rather than guessing a return type from a register. */
static inline void sis_rom_12886(int32_t rec)
{
    SIS_ROM_FN(0x12886u, void (*)(int32_t))(rec);
}

/* $2648C, THE RACE'S END, and the only callee sis_proxwalk still has to
 * leave to Atari. Its flavor $0A arm reaches it when BOTH marbles are
 * standing on the goal, which is one call per two-player race and never
 * in attract; porting it would be a routine nothing this side can
 * exercise, so the shim stays until something else needs it.
 *
 * The record is pushed as a long, as it is at $29E92, and the answer is
 * discarded at the call site. */
static inline void sis_rom_2648c(int32_t rec)
{
    SIS_ROM_FN(0x2648Cu, void (*)(int32_t))(rec);
}

static inline void sis_rom_160f6(int32_t rec, int32_t ground)
{
    SIS_ROM_FN(0x160F6u, void (*)(int32_t, int32_t))(rec, ground);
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

/* $1A8, the BIOS operator counter read, and $1C0, the write back. Both
 * belong to $1464A, the one routine in the cartridge that reads the
 * audit block at all: it takes counter $B, the credit setting, and
 * counter $C, the option word, and writes counter $C back once, with
 * bit 15 stripped. $1A8 lands at $40D8 and $1C0 at $4420.
 *
 * THERE IS A bios_counter IN src/bios.h AND THIS DOES NOT USE IT, which
 * is a map problem and not a preference. That model reads the counter
 * descriptor table at $795A, motherboard BIOS ROM DATA, and the map has
 * no kind for an address below $10000 that is neither a routine nor a
 * trampoline slot: src/gamestate.c hit the same wall at $72A0 and left
 * its $2678 calls cartridge-only for it. Handing the model a field that
 * nothing on the board would read is the shape AGENTS.md bars, so the
 * thunk is called the way the ROM calls it and the model stays where it
 * is until that kind exists. What the two answers decide is pinned on
 * BOTH images by diff_1464a's counter vectors, and stubbing these two
 * is how a host vector drives the same branches. */
static inline int32_t sis_rom_1a8(int32_t n)
{
    return SIS_ROM_FN(0x1A8u, int32_t (*)(int32_t))(n);
}

static inline void sis_rom_1c0(int32_t n, int32_t value)
{
    SIS_ROM_FN(0x1C0u, void (*)(int32_t, int32_t))(n, value);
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
/* $11452'S FIVE REMAINING CALLEES. Eight of its thirteen are ports
 * already; these are what porting it adds. All five are called for
 * effect and none of their answers is read at the call site.
 *
 * $26B2A takes one long, which $11452 passes as zero on both of its
 * arms. $17044, $10504 and $11654 take none. $11654 is the tail every
 * path runs, including the out-of-range one.
 *
 * FOUR AND NOT FIVE: $16EC6 looked like a sixth callee to port against
 * and is sis_level_enter already, so $11452 calls it directly. The
 * frontier check is what said so, and it is the reason it exists. */

/* $2FF40 (FUN_0002ff40): $2BC5C's only callee, and a leaf. It copies a
 * word from $87A28 to $87A48 + n * 2 with n the argument, which is a
 * write INTO the slapstic window and so another command to the PAL
 * rather than a store anybody reads back. Takes one long: $2BC5C
 * sign-extends the two flag bits before pushing them. */
static inline void sis_rom_2ff40(int16_t sel)
{
    SIS_ROM_FN(0x2FF40u, void (*)(int32_t))((int32_t)sel);
}

static inline void sis_rom_17044(void)
{
    SIS_ROM_FN(0x17044u, void (*)(void))();
}

/* $283C2, $1344C and $16E8E: the three callees of $10504 that are
 * still Atari's. None takes a record and only $16E8E takes anything.
 *
 * $283C2, 166 bytes, blanks the alpha layer's top three and bottom
 * three rows on all thirty lines through $37E4 and then prints the
 * coinage message through $3784, twelve entries on one player and
 * twenty-four on two.
 *
 * $1344C, 528 bytes, is the PENDING-DRAW COMMIT, and it is why $10504
 * clears sis_draw_frame, sis_draw_rec and sis_drawn_frame before
 * calling it: the routine returns at once when sis_draw_frame is null,
 * and otherwise paints that record's strip into the tile layer, copies
 * the queued word list behind it, publishes sis_drawn_frame and clears
 * the head again.
 *
 * $16E8E, 56 bytes, clears text rows from the argument up to row $1E,
 * $24 words each, through BIOS $224. It takes ONE LONG and reads only
 * its low word: $16E90 is `move.w ($a,SP),D0w` past the single
 * register it saves. */
/* $118, THE DESCRIPTOR RETIRE, which is the trampoline to $2678: clear
 * the descriptor from all four registration slots and then erase the
 * glyphs it drew. There is a MODELED form of the same service in
 * src/bios.h, bios_dereg, and it still has no caller for the reason
 * src/gamestate.c gives at its own three sites: filling its nested
 * bios_erase needs $72A0 and $401F00, and the map names neither.
 *
 * REACHED BY A DIRECT jsr LIKE $23C AND NOT THROUGH bios_perform, and
 * the difference is which routines honor the C ABI. bios_perform's
 * broad clobber list is for the staged services in bios.c; $2678 is
 * compiled C that saves D2 at $2678 and reads its one long at $8(SP),
 * so an ordinary call through the trampoline is what the ROM's own
 * sites at $1091A and $10E92 compile to.
 *
 * Answers 1 always and no caller reads it, so it is void here. */
static inline void sis_rom_118(uint32_t desc)
{
    SIS_ROM_FN(0x118u, void (*)(uint32_t))(desc);
}

/* $1A668, THE ROW DECODER the $19 upload path calls once per painted
 * row. THREE LONGS, and the order is the push order reversed: $135A6
 * pushes A4 last so the playfield destination is the first argument,
 * $135A4 pushes the tile-bits address second and $135A2 the pen
 * address third. $135B8's `lea ($c,SP),SP` confirms three.
 *
 * Its second argument points INSIDE THE SLAPSTIC WINDOW, which is why
 * this stays a ROM call for now rather than being ported alongside its
 * one caller: there is no way to pin a port of it on the board. */
static inline void sis_rom_1a668(uint32_t dest, uint32_t bits, uint32_t pen)
{
    SIS_ROM_FN(0x1A668u, void (*)(uint32_t, uint32_t, uint32_t))(dest, bits,
                                                                 pen);
}

static inline void sis_rom_16e8e(int32_t from)
{
    SIS_ROM_FN(0x16E8Eu, void (*)(int32_t))(from);
}

/* $16A20, $11B18, $12186 and $18A88: the four callees of $1101E that are
 * still Atari's. $11B18 is the only one with an argument or an answer -
 * it takes a slot and returns a byte state 2 branches on. */
static inline void sis_rom_16a20(void)
{
    SIS_ROM_FN(0x16A20u, void (*)(void))();
}

static inline int32_t sis_rom_11b18(struct sis_player_rec *rec)
{
    return SIS_ROM_FN(0x11B18u, int32_t (*)(struct sis_player_rec *))(rec);
}

static inline void sis_rom_12186(void)
{
    SIS_ROM_FN(0x12186u, void (*)(void))();
}

static inline void sis_rom_18a88(void)
{
    SIS_ROM_FN(0x18A88u, void (*)(void))();
}

/* $15D10, THE ARM $15DB6 TAKES WHEN A MODE OF $23 DID NOT MATCH, and
 * the only one of its two callees still Atari's: $15E24 is
 * sis_chase_mode. One record long and its answer is discarded at the
 * call site. */
static inline void sis_rom_15d10(struct sis_marble_rec *rec)
{
    SIS_ROM_FN(0x15D10u, void (*)(struct sis_marble_rec *))(rec);
}

/* $13EE6, one of $10FCE's eleven calls that is Atari's still. It
 * takes no argument. */
static inline void sis_rom_13ee6(void)
{
    SIS_ROM_FN(0x13EE6u, void (*)(void))();
}

/* $1725A, the per-pool animation step that sis_acid_step_all hands each
 * of the seven records to. One record long, no answer. */
static inline void sis_rom_1725a(struct sis_acid_rec *rec)
{
    SIS_ROM_FN(0x1725Au, void (*)(struct sis_acid_rec *))(rec);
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

/* $13ADE, THE REASSEMBLY, which cases 4 and $B of $253EC both ask
 * whether the marble has finished re-forming after a fall. Its answer
 * is a word in case 4 and a long in case $B: $255D6 is `move.w D0w,D2w`
 * where $2590E tests the whole register, so a caller reading the long
 * is reading whatever the high half held. */
static inline int32_t sis_rom_13ade(struct sis_player_rec *rec)
{
    return SIS_ROM_FN(0x13ADEu, int32_t (*)(struct sis_player_rec *))(rec);
}

/* $13D38, THE MARBLE BEING EATEN, which is a different event from
 * $13ADE above and not its other half. Case $A tests the full long. */
static inline int32_t sis_rom_13d38(struct sis_player_rec *rec)
{
    return SIS_ROM_FN(0x13D38u, int32_t (*)(struct sis_player_rec *))(rec);
}

/* $176D2, which case 9 runs ahead of the animation step. */
static inline void sis_rom_176d2(struct sis_player_rec *rec)
{
    SIS_ROM_FN(0x176D2u, void (*)(struct sis_player_rec *))(rec);
}

/* $1605C, the mode dispatcher $15E24 runs once it has written the
 * mode and the speed. 82 bytes, one record long. */
static inline void sis_rom_1605c(int32_t rec)
{
    SIS_ROM_FN(0x1605Cu, void (*)(int32_t))(rec);
}

/* $117B2 HAS NO SHIM LEFT HERE, and this is where its three stragglers
 * were. $11452 is sis_game_start, $1101E is sis_game_step and $1464A is
 * sis_boot_init, so every one of the main loop's eight callees is now
 * reached as an ordinary C call. The other five went first: $100E0,
 * $13A98, $158AC, $26F3E and $28DEA. */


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
int32_t sis_rom_1a8(int32_t n);
void sis_rom_1c0(int32_t n, int32_t value);
void sis_rom_16f6c(void);
void sis_rom_13ee6(void);
void sis_rom_1725a(struct sis_acid_rec *rec);
void sis_rom_18dca(void);
void sis_rom_26d8a(void);
void sis_rom_28972(void);
void sis_rom_2822e(void);
int32_t sis_rom_13ade(struct sis_player_rec *rec);
int32_t sis_rom_13d38(struct sis_player_rec *rec);
void sis_rom_176d2(struct sis_player_rec *rec);
void sis_rom_1605c(int32_t rec);
void sis_rom_15d10(struct sis_marble_rec *rec);
void sis_rom_2ff40(int16_t sel);
void sis_rom_17044(void);
void sis_rom_118(uint32_t desc);
void sis_rom_16e8e(int32_t from);
void sis_rom_16a20(void);
int32_t sis_rom_11b18(struct sis_player_rec *rec);
void sis_rom_12186(void);
void sis_rom_18a88(void);
void sis_rom_1a668(uint32_t dest, uint32_t bits, uint32_t pen);
void sis_rom_2ffb8(int32_t bank);
void sis_rom_12886(int32_t rec);
void sis_rom_2648c(int32_t rec);
void sis_rom_160f6(int32_t rec, int32_t ground);
void sis_rom_2ff28(int32_t bank);
void sis_rom_1a41e(void);
void sis_rom_160d4(int32_t rec);
void sis_rom_180be(void);
void sis_rom_17346(int32_t from, int32_t to);
struct sis_marble_rec;
struct sis_actor_rec;
struct sis_mini_rec;
struct sis_player_rec;
struct sis_actor_spawn;
struct sis_timer;

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
