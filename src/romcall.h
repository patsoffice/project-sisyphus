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

/* THE THREE $121B8 STILL REACHES. Its port closed twenty-two call
 * boundaries and opened five, which is the shape of substituting a
 * hub: every callee that was already ours stops being an entry patch
 * and those become new ones. $29CCE and $12886 have since left the
 * list, and sis_rom_2648c, which porting it opened, has since gone
 * the same way.
 *
 * $160F6 takes the record AND the ground long $1CC62 just answered,
 * the only two-argument one. $18A1E is handed a HUD RECORD rather than
 * a player record, which is why its argument is spelled from
 * sis_hudrec at the call site. $1706C is the tail's last ROM call.
 *
 * All three discard their answers at the call site, so all three are
 * void here rather than guessing a return type from a register. */
/* $2648C IS A PORT NOW, sis_restore_point in src/heightfield.h, and the
 * note that was here said porting it "would be a routine nothing this
 * side can exercise". That was true of ab_sub and false of the suite:
 * diff_collide_leaves had already been PLANTING the call for as long as
 * the note stood. An unreachable routine is covered by planting it, not
 * left to Atari - see tests/phosphor/routines.rhai's unreachable rows. */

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

/* $1BA, the BIOS playtime accounting, which $16A20 calls once as a
 * round ends and $10504 calls as the next one starts. It lands at
 * $43D6, and what it does is bill elapsed time: it takes the delta
 * between the free-running tick at $401FF8 and its own last reading at
 * $401F82, adds that delta to the per-player accumulators at $401F86
 * and $401F8A as the bits of the mask byte at $401F81 allow, adds it
 * unconditionally to the total at $401F8E, and then stores the
 * ARGUMENT as the new mask.
 *
 * SO THE ARGUMENT APPLIES FROM NOW ON, NOT TO THE INTERVAL JUST
 * CLOSED, and that is why $16A20 passes it at the top of the routine
 * rather than the bottom. 1 bills player one, 2 bills player two, 0
 * bills neither and still advances the total. $16A20 computes
 * `survivor index + 1`, so a lone survivor in slot 0 passes 1 and the
 * machine stops charging the player who went out.
 *
 * IT ANSWERS THE ACCUMULATOR'S ADDRESS and both callers discard it. */
static inline void sis_rom_1ba(int32_t mask)
{
    SIS_ROM_FN(0x1BAu, void (*)(int32_t))(mask);
}

/* $1C6, THE RANK LOOKUP, trampoline to $4686: hand it a score and it
 * answers where that score places in the high score table, or TEN for a
 * score that does not place. $11B18 asks first and returns 0 without
 * drawing anything on ten, so this is the gate on the whole initials
 * screen.
 *
 * TEN AND NOT -1, which is what the OTHER high score entry uses for the
 * same condition: $1B4 answers -1 for a rank of ten or more, and
 * $11AD8's note records that. A port testing for a negative answer here
 * would draw the screen for every score. */
static inline int32_t sis_rom_1c6(int32_t score)
{
    return SIS_ROM_FN(0x1C6u, int32_t (*)(int32_t))(score);
}

/* $142, THE DESCRIPTOR REGISTER, and $118 below is its other half: this
 * one takes a slot, that one gives it back. $11B18 registers two
 * descriptors on the way in and retires the same two on the way out,
 * which is what puts its text on screen for the length of the entry and
 * takes it off again.
 *
 * NOT bios_register, FOR THE REASON $118'S NOTE GIVES at its own site:
 * the modeled form in src/bios.h needs the six registration tables as
 * fields, and a host fixture that cannot fill them is handed a service
 * that reads nothing. The thunk is called the way the ROM calls it and
 * the model stays where it is.
 *
 * Answers the slot it took, and neither call site reads it. */
static inline void sis_rom_142(uint32_t desc, int32_t attr)
{
    SIS_ROM_FN(0x142u, void (*)(uint32_t, int32_t))(desc, attr);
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

/* $1A41E, the other of the two $1A236 runs after taking the screen
 * down. 38 bytes, the shortest routine on the frontier, it takes
 * nothing and answers nothing, and $1A236 is its only caller.
 *
 * $16F6C STOOD HERE AND IS NOW sis_paint_rows in upload.c. The note
 * that went with it said $16F6C was "where the per-level access words
 * at $239A0 and $239AC are stored into sis_access_idx_arg and
 * sis_access_fixed_arg", and the disassembly does not bear that out:
 * $16F6C only READS the two cells, at $16F76, $16F86 and $1702C, and
 * hands them to the bank routines. It is $1A236 and $10504 that store
 * them, which is the same reason the note gave for why they do it
 * first. */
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

/* $16E8E: the one callee of $10504 still Atari's, and it is the only
 * one of them that ever took anything. $283C2 is sis_border_draw and
 * $1344C is sis_upload; both stood in this note and are ported.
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

/* $11B18 WAS THE LAST CARTRIDGE ROUTINE IN THIS FILE and is
 * sis_initials_enter now. $12186, $18A88, $13EE6, $2FF40 and $16A20 all
 * left the list before it, and nothing cartridge-side is left to
 * declare: every thunk below this point goes to the BIOS.
 *
 * ALL FIVE OF THE LAST ONES WERE ROUTINES NOTHING REACHES, on the
 * census's list that no recording enters, and the note that stood here
 * said porting them "buys a check no instrument here can run". That was
 * true of ab_sub and false of the suite. A staged host vector reaches a
 * routine a movie cannot: diff_18a88, diff_16a20 and diff_11b18 each
 * step over every callee and compare the sequence of calls, and
 * diff_11b18 goes further and FORCES a callee's answer, because
 * $11B18's every arm sits behind what BIOS $1C6 reports. */
/* $1D1EC AND $1778E, THE TWO CALLEES sis_acid_step STILL REACHES. The
 * first runs only when a pool's animation wraps onto its terminator and
 * the position has just been folded; the second runs for every live
 * pool whether it advanced or not, which is why a vector that never
 * wraps still enters it. Both take one record long and answer nothing.
 *
 * $1725A ITSELF IS sis_acid_step NOW, so its thunk is gone from here.
 * The pair below is what porting it moved onto the frontier: the walk
 * $17230 reaches the step as a C call, and the step reaches these two
 * by address. */


/* $28D02 HAS ITS NAME NOW and is sis_seam_stash in display_tiles.c.
 * The note here used to say the pair "reads as putting something on
 * screen and taking it off again, but nothing here has been shown
 * that". The save branch shows it: $28D4C and the three after it store
 * the row index and that index plus $10, $20 and $30 over the words
 * they just read aside, and a playfield cell word is a tile code, so
 * the stamp draws. */

/* $2822E IS sis_deadman IN sysctl.c NOW, and it is the one port with no
 * shim and no entry patch: four bytes cannot hold a six-byte JMP, and
 * with both its callers substituted Atari's `jsr`s to it never run, so
 * there is nothing to redirect. The note here used to name only the
 * $251DE site and never said the callee hangs. */

/* $176D2, which case 9 runs ahead of the animation step. */
/* $117B2 HAS NO SHIM LEFT HERE, and this is where its three stragglers
 * were. $11452 is sis_game_start, $1101E is sis_game_step and $1464A is
 * sis_boot_init, so every one of the main loop's eight callees is now
 * reached as an ordinary C call. The other five went first: $100E0,
 * $13A98, $158AC, $26F3E and $28DEA. */

/* $2FFB8, $2FF28 AND $2FF40 WERE ALL HERE, and all three are ports
 * now: see src/slapstic.h.
 *
 * THE NOTE HERE SAID $2FF40 "is NOT, and cannot be" one, because "its
 * own instruction prefetch at $2FF5A is what arms the slapstic's
 * alt-select, so relocating the code removes the unlock". THE
 * MECHANISM WAS EXACTLY RIGHT, to the address: slapstic-trace reports
 * 2FF54@2FF5A active -> alt-valid. Porting the routine as plain C on
 * 2026-12-29 reproduced project-sisyphus-z83d's failure chain, an
 * address error at $818B9 inside sis_tsearch.
 *
 * WHAT WAS WRONG WAS "CANNOT". The address is a parameter, not a
 * barrier: `disasm slapstic-encode` proves code at a given org on the
 * emulator's own core with every bus cycle fed to the chip, and pads
 * it with NOPs until no prefetch of ours reaches a matcher. What it
 * took was asking for a FRAGMENT - no arm, no commit - rather than for
 * a bank switch, because $2FF40 is one step inside $2BC5C's
 * transaction and a whole switch spliced into the middle of one
 * performs the arm and the commit twice. That mistake is worth
 * recording too: it left the bank on 2 where Atari leaves it on 1,
 * with the chip never faulting and the trampolines doing exactly what
 * they were proven to do. */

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

/* $10C, the BIOS entry $28E00 calls to format a value as HEX. It lands
 * at $3A08, which walks the value four bits at a time from the right:
 * mask, add 7 above 9, add $30, store with predecrement, shift right
 * four, loop on DBF. A value of zero gets a single '0' at $3A1C.
 *
 * THREE LONGS GO IN AND $3A08 READS FOUR. Value at 8(sp), destination
 * at $C(sp) and width at $10(sp) are what $28E1A pushes; the compare at
 * $3A3E reads a WORD at 22(sp) and tests it against 1, which picks a
 * space over a '0' for the positions left once the value runs out. That
 * long is never pushed, so the flag comes from the caller's own saved
 * D2 - and $28E00 is the ONLY jsr to this slot in the 128KB program.
 *
 * SO THIS THUNK CANNOT BE COMPARED ON ITS OUTPUT, only on its
 * arguments. Our stack holds something different at 22(sp) than
 * Atari's does, by construction, and no port can fix that from this
 * side. diff_28e00 steps the call over for exactly that reason. */
static inline void sis_rom_10c(int32_t value, int32_t dest, int32_t width)
{
    SIS_ROM_FN(0x10Cu, void (*)(int32_t, int32_t, int32_t))(value, dest,
                                                            width);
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
void sis_rom_10c(int32_t value, int32_t dest, int32_t width);
void sis_rom_14e(void);
void sis_rom_21e(int32_t index, int32_t value);
void sis_rom_1b4(int32_t rank, uint32_t rec);
void sis_rom_1ba(int32_t mask);
int32_t sis_rom_1c6(int32_t score);
void sis_rom_142(uint32_t desc, int32_t attr);
int32_t sis_rom_1a8(int32_t n);
void sis_rom_1c0(int32_t n, int32_t value);
void sis_rom_118(uint32_t desc);
struct sis_marble_rec;
struct sis_actor_rec;
struct sis_mini_rec;
struct sis_player_rec;
struct sis_actor_spawn;
struct sis_timer;

#endif /* __m68k__ */

#endif /* SISYPHUS_ROMCALL_H */
