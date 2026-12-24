/* Shims that let the genuine ROM call our ports.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Built into the ROM3 window at $30000 by rom3.ld, never into the
 * cartridge image. A patched call site in the Atari ROM reaches one
 * of these instead of its own routine, so the real game drives our
 * code with its real inputs in its real order - see rom3.ld for why
 * that is worth having and tests/phosphor/callrec.rhai for how the
 * two runs are compared.
 *
 * NO ASSEMBLY NEEDED, which is the pleasant part. The ROM calls these
 * routines with their arguments as longs on the stack and takes the
 * answer in D0, and that is exactly the m68k C convention: a function
 * of one int32_t reads it from 4(sp) and returns in D0 without a shim
 * instruction being written. Register preservation comes free the
 * same way - the ABI's callee-saved set, d2-d7/a2-a6, is a superset
 * of what the ROM's own routines keep.
 *
 * A shim therefore does one thing: supply the context our port takes
 * and the ROM's does not, because the ROM spells its addresses as
 * instruction literals where we carry them in a struct.
 *
 * ORDER IS PART OF THE CONTRACT. rom3.ld puts .rom3_shim first and
 * the call-site patcher writes these addresses into the ROM, so a
 * shim that moved between builds would strand every patch. Add at the
 * end, never in the middle.
 */
#include <stdint.h>

/* board.h for sis_board_sight and dchain.h for the two contexts that
 * point at it: $14966's closure reaches $150D0 and $1BB08, and this
 * file is the board wiring for the ROM3 image the way board_rsp.c is
 * for the cartridge. */
#include "board.h"
#include "dchain.h"
#include "extents.h"
#include "frame.h"
#include "machine.h"
#include "memmap.h"
#include "phys.h"
#include "records.h"
#include "respawn.h"
/* struct sis_script_entry in full: rom3_12dae overlays one on the ROM's
 * own list entry, which slots.h's forward declaration cannot do. */
#include "scriptdata.h"
#include "spawn.h"
#include "setup.h"
#include "slots.h"
#include "particles.h"
#include "collide.h"
#include "terrain.h"
#include "tile.h"
#include "vblank.h"

/* Prototypes for the shims. Nothing in this image calls them - the
 * patched ROM does - but -Wmissing-prototypes is right to ask, and a
 * declaration is the only place their ABI is written down in C. */
/* The leading underscore is deliberate and stays: this is the symbol
 * rom3.ld's ENTRY() names, and the convention marks a name the LINKER
 * reaches rather than C - the same reason crt0.S has _cart_entry. The
 * reserved-identifier rule is right in general and wrong for an entry
 * point, so it is suppressed here and nowhere else. */
/* NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
void _rom3_entry(void);
int32_t rom3_1abd4(int32_t key);
void rom3_1a9cc(uint32_t dst, uint32_t src);
int32_t rom3_26b66(int32_t v);
int32_t rom3_158ac(int32_t id);
void rom3_121a6(void);
void rom3_1ad54(uint32_t hdr, int32_t origin, int32_t skew, int32_t limit,
                int32_t last);
void rom3_26b88(void);
void rom3_1aa38(int32_t flag, int32_t ref, uint32_t groups);
void rom3_18fd0(void);
int32_t rom3_28c38(uint32_t rec);
int32_t rom3_1b5a6(int32_t v);
void rom3_12886(uint32_t slot);
void rom3_18dca(void);
void rom3_28608(uint32_t slot, int32_t delta);
void rom3_253bc(uint32_t slot);
void rom3_1bb50(void);
void rom3_158f6(uint32_t slot);
void rom3_158cc(void);
int32_t rom3_12d6e(void);
void rom3_26b10(void);
int32_t rom3_1c61e(int32_t v);
int32_t rom3_1a80a(uint32_t a, uint32_t b);
void rom3_1a7a8(int32_t pass);
int32_t rom3_13ade(uint32_t rec);
int32_t rom3_13d38(uint32_t rec);
void rom3_1c014(uint32_t slot);
void rom3_1b12a(uint32_t rec);
void rom3_1c676(void);
int32_t rom3_1cc62(int32_t rebuild);
void rom3_13334(uint32_t slot);
void rom3_261bc(uint32_t slot, int32_t thresh);
void rom3_1a668(uint32_t dest, uint32_t bits, uint32_t pen);
int16_t rom3_177f8(int32_t lane, int32_t row, int32_t dir);
void rom3_1caba(void);
int32_t rom3_1216a(int32_t v);
int32_t rom3_28468(void);
void rom3_26196(uint32_t slot);
void rom3_28dea(void);
void rom3_12f44(uint32_t rec, int32_t sub, uint32_t ptr);
void rom3_1706c(uint32_t slot);
void rom3_1605c(uint32_t slot);
void rom3_160ae(uint32_t slot, int32_t idx);
int32_t rom3_15c46(uint32_t slot);
int32_t rom3_12dae(uint32_t rec);
void rom3_180be(void);
void rom3_18a1e(uint32_t rec);
void rom3_26b2a(int32_t level);
void rom3_28f28(uint32_t str, int32_t n);
void rom3_10456(void);
void rom3_14966(uint32_t slot);
void rom3_1493c(void);
void rom3_18e6c(int32_t a, int32_t b);
void rom3_286ee(uint32_t wordaddr, int32_t idx);
void rom3_10392(void);
void rom3_25b40(uint32_t rec);
void rom3_13068(uint32_t rec);
void rom3_12fd0(void);
void rom3_28624(void);
void rom3_1815a(uint32_t slot);
void rom3_17f66(uint32_t slot);
void rom3_283c2(void);
void rom3_15a12(int p1, int p2);
void rom3_14c46(int p1, int p2);
void rom3_17346(int p1, int p2);
void rom3_12dfa(int p1, int p2);
void rom3_1bbaa(void);
void rom3_1b5c2(uint32_t slot);
void rom3_160d4(uint32_t rec);
void rom3_15884(void);
void rom3_15bd0(uint32_t rec, int32_t grant, int32_t clear);
int32_t rom3_1bc88(uint32_t rec);
void rom3_25e7c(uint32_t rec, int32_t mode);
int32_t rom3_175c8(uint32_t rec);
int32_t rom3_1881c(uint32_t rec);
void rom3_25df6(uint32_t rec);
int32_t rom3_1cd00(uint32_t rec, uint32_t drv, int32_t idx);
void rom3_1bab2(uint32_t rec);
void rom3_1bb08(uint32_t rec);
void rom3_1b9cc(uint32_t rec, int32_t flag);
int32_t rom3_17cb8(uint32_t rec, int32_t x, int32_t y, int32_t r);
void rom3_2637a(uint32_t rec);
void rom3_262b2(uint32_t rec);
void rom3_1bb28(uint32_t rec);
void rom3_1924e(uint32_t rec);
void rom3_19d94(uint32_t rec);
int rom3_14e92(uint32_t rec);
void rom3_25bae(uint32_t rec, int32_t sub);
void rom3_29cce(uint32_t rec);
void rom3_160f6(uint32_t slot, int32_t ground);
void rom3_189e2(void);
void rom3_1725a(uint32_t rec);
void rom3_17230(void);
void rom3_1912c(void);
void rom3_28232(void);
void rom3_1844a(void);
void rom3_15d10(uint32_t rec);
void rom3_1953e(uint32_t rec);
void rom3_285b0(uint32_t slot, int32_t idx);
int32_t rom3_18f46(int32_t bank, int32_t iden);
int32_t rom3_19460(int32_t x, int32_t y);
int32_t rom3_193d8(uint32_t rec, int32_t x, int32_t y);
int32_t rom3_1937c(uint32_t rec);
void rom3_19976(uint32_t rec);
void rom3_1960e(uint32_t rec);
void rom3_19692(uint32_t rec);
void rom3_1973c(uint32_t rec);
void rom3_198bc(uint32_t rec);
void rom3_194ba(uint32_t rec);
void rom3_1778e(uint32_t rec);
void rom3_1d1ec(uint32_t rec);
void rom3_1d242(uint32_t rec);

/* The image base, as board.c spells it: NULL, with every address
 * absolute, which is what makes our C run on a board at all. */
#define ROM3_MEM ((uint8_t *)0)

/* A slot the ROM passes by address, turned into the pointer our port
 * wants. `ROM3_MEM + slot` reads naturally and says the same thing, but
 * it is arithmetic on a null pointer and so undefined however reliably
 * it has worked; cppcheck is right to call it. This is SIS_AT's board
 * arm spelled where ROM3_MEM already lives. */
#define ROM3_SLOT(a) ((uint8_t *)(uintptr_t)(a))

/* $1ABD4's two bounds used to be duplicated here from board.c, as a
 * struct this file had to keep in step by hand. They are
 * sis_tsearch_bounds in the generated map now, so there is nothing to
 * keep in step: the routine reads the cell and the shim passes only
 * what the ROM passes. */

/* The linker script's ENTRY, which this image has no use for: nothing
 * starts here, every shim is called from outside. It is first so that
 * a stray jump to the window's base lands on an rts rather than in the
 * middle of a shim. The patcher reads each shim's address out of the
 * ELF rather than assuming $30000, so nothing depends on which symbol
 * leads. */
__attribute__((section(".rom3_shim"))) void _rom3_entry(void)
{
}

/* $1ABD4: find a word in a sorted table, answer its index. A true
 * leaf - it calls nothing - which is why it is the first one
 * substituted. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1abd4(int32_t key)
{
    return sis_1abd4(key);
}

/* $1A9CC: pack a terrain strip into the playfield's bitplane form.
 * A true leaf like $1ABD4 - every helper it uses is a static inline -
 * and APPENDED rather than inserted, because a shim's address is what
 * the call-site patcher writes and moving one would need every patch
 * recomputed.
 *
 * NO CONTEXT, which is the point of taking this one second. $1ABD4
 * needed its two bounds duplicated from board.c, and that debt is
 * still sitting above. This routine's whole input is two stack
 * arguments, so there is nothing to duplicate: the ROM reads them at
 * $4(A7) and $8(A7), which is exactly where the m68k C convention puts
 * them, so the shim is a plain call with no assembly.
 *
 * VOID, so the comparison is not D0. It writes 54 bytes to `dst` -
 * five rounds of ten and one of four - and that written region is the
 * answer tests/phosphor/ab_sub.rhai has to compare. */
__attribute__((section(".rom3_shim"))) void rom3_1a9cc(uint32_t dst,
                                                       uint32_t src)
{
    sis_1a9cc(dst, src);
}

/* $26B66: push a byte at the queue cursor and advance it, clamped.
 *
 * IT USED TO RE-SPECIALIZE HERE, and that was the worst wrapper in the
 * table. The ROM has a separate routine per queue with the cursor and
 * cap as instruction literals, while the port had one generalized
 * sis_qpush and a context per queue, so this shim re-pushed two longs
 * it was never handed: 113 cycles of wrapper on a 97-cycle routine,
 * which is most of the 2.23x it reported, against a body already at
 * 1.07x.
 *
 * THE FIX WAS NOT TO GENERALIZE LESS. sis_qpush has to keep taking its
 * pair - wirecheck settles that the board wires two different queues
 * through its six call sites, $400408 and the $4003BC one $18F52
 * hardcodes, so no map constant serves them all. What moved is the
 * SPECIALIZATION: sis_26b66 carries $26B66's own pair the way the ROM
 * carries it, in the same translation unit as the push so it inlines,
 * and this becomes one instruction.
 *
 * It returns int32_t only because the ROM leaves D0 holding the byte
 * it was passed; nothing reads it, and ab_sub compares the CELL and the
 * byte written rather than D0. The type has to match the port's for the
 * jump to be bare, which is $177F8's rule again. */
__attribute__((section(".rom3_shim"))) int32_t rom3_26b66(int32_t v)
{
    return sis_26b66(v);
}

/* $158AC: play a sound, unless suppressed.
 *
 * A BARE FORWARD NOW, AND IT USED TO PERFORM THE DELIVERY ITSELF. That
 * was the bug: a shim can only be reached by a caller that arrives at
 * the patched ROM entry, so it covered Atari's call sites and none of
 * ours. Our own C raises sound at 126 places, every one of them a
 * direct call to sis_sound, and nine of the thirty-four sound-raising
 * ROM routines are substituted - so their sounds staged a byte and
 * stopped there while the rest of the game played normally.
 *
 * sis_sound DELIVERS, under `#ifdef __m68k__` and through
 * bios_perform, exactly as bios.c's staged services have always done.
 * Its note carries the argument layout and the register reasoning.
 * This shim is left because the ROM entry still has to resolve, and
 * $158AC's own two callers inside $15884 reach it.
 *
 * STILL `delivery` TO wirecheck, because the split survives in one
 * respect that matters to it: the port's answer on the suppressed path
 * is the ROM's own moveq 0, while the enabled path answers whatever
 * the BIOS left in D0, so the row's wrapper is not a collapsible
 * cost. */
__attribute__((section(".rom3_shim"))) int32_t rom3_158ac(int32_t id)
{
    return sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR,
                     (uint8_t)id);
}

/* $121A6: clear the colour RAM. Zero arguments, like the ROM, so this
 * is a bare jmp - and it is the first substituted routine whose whole
 * input is a HARD cell: nothing is passed, the base and the count are
 * both facts about the board. */
__attribute__((section(".rom3_shim"))) void rom3_121a6(void)
{
    sis_palclear();
}

/* THE PAINTER, and the question it was substituted to answer has been
 * answered. This note used to assert a standing bug in the port -
 * paint_cell's values coming out wrong with every input verified
 * identical - and that claim has not survived its own experiment.
 *
 * WRONG MEANT WRONG AGAINST AN EXPECTATION, and the expectation was
 * read off the routine rather than asked of the ROM. Three things
 * disagree with it now. diff_1ad54 plants headers into the GENUINE
 * cartridge and reads the painted cell words back, and 21 vectors of it
 * pin the value arithmetic itself: the base add, the bit-3 negate, the
 * corner and edge placement. This substitution hands our code the real
 * game's own arguments, level record and step table, and agrees on 60
 * calls at fourteen longs spread across the live region. And the game
 * plays through. Nothing in the repo shows a wrong value.
 *
 * THE INPUTS WERE NEVER WRITTEN DOWN, which is the reason this is left
 * unsupported rather than closed: no record says which header produced
 * the values that started it, so the one vector that would settle
 * whose behaviour it is cannot be written. If it resurfaces, plant it
 * in diff_1ad54 FIRST, against Atari's code. A PORT THAT REPRODUCES
 * WHAT THE ROM DOES on input the game never generates is not buggy -
 * reproducing it is the point - and Atari's code need not have covered
 * every input its own callers could not reach.
 *
 * THE CEREMONY HAS TO BE PERFORMED, not staged. The painter asks
 * $2BC5C for a guarded sequence of window reads chosen by a flag word,
 * and those reads have hardware effects - $2BC5C masks interrupts and
 * touches $080000 and $086984. Recording the request and skipping the
 * access would change what the painter then READS, so the comparison
 * would be against a machine in a different state. On a board the
 * entry is simply there to be called, as BIOS slot $23C was for the
 * sound. */
static void rom3_bank_perform(uint32_t entry, uint16_t arg)
{
    /* `entry` is the ROM address itself - sis_access_seq is $2BC5C -
     * and the routine reads only the low word of its one long. */
    ((void (*)(int32_t))(uintptr_t)entry)((int32_t)arg);
}

/* .bss, NOT an initialiser, and rom3.ld explains where that lands.
 * An initialised writable object would need its image copied into RAM
 * before first use and there is no startup path here - the shims are
 * entered cold by a ROM that knows nothing about us. So the hook is
 * assigned in the shim, once per call, which costs one store. */
static struct sis_accessreq rom3_paint_bank;

/* The painter's three addresses, all from the map. SIS_STEPS_ADDR is
 * the ROM kind, and this is the target it exists for: the genuine
 * cartridge, where the table sits at Atari's own address. Our own
 * cartridge relocates the data run and board.c computes it instead. */
static const struct sis_paint rom3_paint = {
    .lvlrec = SIS_LVLREC_ADDR,
    .steps = (const uint8_t *)(uintptr_t)SIS_STEPS_ADDR,
    .cells = SIS_DRIVEREC_ADDR,
    .bank = &rom3_paint_bank
};

__attribute__((section(".rom3_shim"))) void rom3_1ad54(uint32_t hdr,
                                                       int32_t origin,
                                                       int32_t skew,
                                                       int32_t limit,
                                                       int32_t last)
{
    rom3_paint_bank.perform = rom3_bank_perform;
    /* The ROM pushes the strip record's ADDRESS, so the shim is where
     * it becomes the record. */
    sis_1ad54(&rom3_paint, (const struct sis_level_strip *)ROM3_SLOT(hdr),
              (int16_t)origin, (int16_t)skew,
              (int16_t)limit, (int16_t)last);
}

/* $26B88: drain the byte stack, applying one patch record per byte.
 *
 * THE CONSUMER OF $26B66, which is the reason to take it next. The
 * queue $26B66 pushes into is this routine's stack - one cell, named
 * once: `sp` is the cursor long at SIS_DISPQ_ADDR and the stack bytes
 * are the four above `floor`, which is the same +4 and +7 the queue
 * push already works to. So the pair is now ours on both ends, and a
 * byte pushed by our code is popped by our code with the ROM's own
 * records in between.
 *
 * ZERO ARGUMENTS, like $121A6: the ROM takes nothing and every address
 * it works from is an instruction literal, so the shim is a bare call
 * and the whole input is context. Two of those four addresses were
 * board.c literals until this routine needed them; they are
 * sis_rectab and sis_dsttab in the map now, measured rather than
 * assumed - see the cells for how the two extents corroborate.
 *
 * The tables are ROM cells, which is to say Atari's own addresses.
 * That is right HERE and only here: this image is linked against the
 * genuine cartridge. Our own cartridge reaches the same records
 * through board.c off sis_cartdata_1d35f.
 *
 * COLLAPSED TO A TAIL JUMP. The four addresses were a struct here for
 * 53 cycles of wrapper on a 143-cycle routine, and board.c spelled the
 * SAME four through B_F408, B_F40C, B_RECTAB and B_DSTTAB. sis_26b88
 * reads them in place and takes nothing, as the ROM does. */

__attribute__((section(".rom3_shim"))) void rom3_26b88(void)
{
    sis_26b88();
}

/* $1AA38: classify 22 terrain groups, a word of answer per group.
 *
 * THE FIRST SUBSTITUTED ROUTINE THAT CALLS ANOTHER OF OURS, which is
 * the whole reason to take it. $158AC calls out too, but to the BIOS,
 * and its shim performs that delivery itself. This one calls $1ABD4 -
 * once, at $1ABBE, its only callee - and in this image that call does
 * not go to Atari's routine or through rom3_1abd4: our sis_1aa38 calls
 * our sis_1abd4 directly, the way our cartridge will. The linker
 * pulled it into the closure without being told to.
 *
 * SO THE DEPENDENCY IS IN THE OUTPUT. Every word this routine stores
 * is the search's answer - wr_w(at - 8, sis_1abd4(code)) - which means
 * a correct group array proves both routines, and a wrong one is
 * ambiguous between them. That ambiguity is affordable HERE and only
 * here, because $1ABD4 is substituted and has agreed with the ROM on
 * every call check-sub has recorded. Picking a caller whose callee is
 * not already proven would buy a failure nobody can place.
 *
 * Three long arguments, each tested as its low word by the ROM
 * ($1AA58 tst.w sp@(50), $1AA3C move.w sp@(54)), so the C convention
 * matches without a cast beyond the narrowing the port already does.
 *
 * The context is one RAM cell and one ROM table. keyptr is sis_lvlrec,
 * which the painter already names, and the ROM reads it TWO LOADS DEEP
 * - $400474 holds a pointer to the pointer - which the port does too.
 * difftab is a pointer rather than an address, so it is spelled the
 * way the painter's steps are: Atari's address, cast, correct for this
 * image alone. */
static const struct sis_tclass rom3_tclass = {
    .keyptr = SIS_LVLREC_ADDR,
    .difftab = (const uint8_t *)(uintptr_t)SIS_DIFFTAB_ADDR
};

__attribute__((section(".rom3_shim"))) void rom3_1aa38(int32_t flag,
                                                       int32_t ref,
                                                       uint32_t groups)
{
    sis_1aa38(&rom3_tclass, flag, ref, groups);
}

/* $18FD0: expand the level header's run-length stream into the
 * reference words.
 *
 * Pairs of a count and a value until a count of zero, and both guards
 * read backwards easily: $18FE4 tests the count BEFORE reading the
 * value, so the terminator costs one word and not two, and $18FF2
 * compares SIGNED, so a negative count writes nothing while still
 * consuming its value word.
 *
 * ZERO ARGUMENTS, both cells instruction literals, so the shim is a
 * bare call like $121A6's. Neither cell is new to the map as an
 * address, but sis_refs is new as a NAME: $400478 was spelled four
 * different ways - .refs here, .sums and .extb in board_rsp.c, .lanes
 * in slots.h - which is the count `make ramaudit` exists to push down.
 * This routine is the one that fills it, so it is the right place for
 * the name to land. */
__attribute__((section(".rom3_shim"))) void rom3_18fd0(void)
{
    sis_18fd0();
}

/* $28C38: a three-level countdown over a record, answering a bit mask.
 *
 * THE CHEAPEST SHIM YET, and worth saying why: no context at all. The
 * ROM reads its one argument at $4(A7) and every other address it
 * touches is an offset INSIDE that record - +4 and +2 the two byte
 * stages, +0 the word - so there is nothing for a shim to supply and
 * nothing new for the map to name. $1A9CC was the last one like this.
 *
 * It also answers in D0, which few of the substituted routines do, so
 * the comparison gets a real return value rather than only a written
 * region: 2 when the word moved and 3 when it reached -1, since
 * $28C68 ORs in bit 0 and falls through to the bit 1 OR. */
__attribute__((section(".rom3_shim"))) int32_t rom3_28c38(uint32_t rec)
{
    return sis_28c38((struct sis_clock *)ROM3_SLOT(rec));
}

/* $1B5A6: the absolute value of a long.
 *
 * A PURE FUNCTION, the only one substituted so far: no memory, no
 * context, one argument in and one answer out, so the shim is a plain
 * forward and D0 is the whole comparison.
 *
 * ITS ARGUMENT IS ALWAYS NEGATIVE where the game reaches it, which is
 * what makes a two-instruction routine worth comparing at all. Checked
 * before the shim was written rather than after: every call from frame
 * 562 on arrives with the sign bit set ($FFFF623F, $FFFF8FF1 and so
 * on), so the negate is executed every time and a port that returned
 * its argument unchanged would fail on the first call. Three of the
 * last four routines agreed vacuously on the first attempt, and this
 * is the check that costs a minute and saves the rebuild. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1b5a6(int32_t v)
{
    return sis_abs32(v);
}

/* $12886: swap the two longs at the head of a slot record.
 *
 * Five instructions in the ROM and no context: one stack argument, and
 * the only memory it touches is the record that argument points at.
 *
 * BOTH SIDES WRITE THE SAME TWO LONGS, which is what makes it worth
 * comparing, and is the check the last candidate failed. $288F8 was
 * backed out because Atari's copy changes no work RAM at all - its
 * whole effect is a BIOS call - so our port's latch write had nothing
 * to be compared against. Here the witness is the record itself,
 * produced by both.
 *
 * The swap is also observably a swap: at its one call in the window the
 * two longs are $1FD40 and $10F91, so a port that did nothing would
 * differ. Equal values would have made it another vacuous pass, and
 * that was checked before this shim was written.
 *
 * `mem + slot` is how collide.c forms the pointer, and on a board the
 * argument IS the pointer. */
__attribute__((section(".rom3_shim"))) void rom3_12886(uint32_t slot)
{
    sis_swapvel((struct sis_rec_head *)(void *)ROM3_SLOT(slot));
}

/* $18DCA: advance the bouncing objects, reflecting them off the edges.
 *
 * Ten-byte records of x, y, dx, dy in 16.4 fixed point, as many as the
 * count byte names. The ORDER is the whole difficulty and the port's
 * header spells it out: the commit test runs after the negations but
 * against the candidate computed from the ORIGINAL velocity, so a frame
 * that bounces does not move at all.
 *
 * Zero arguments: both the record base and the count are instruction
 * literals, the base being the cell block the painter also writes.
 *
 * THE STRONGEST WITNESS SO FAR, and both pre-checks were run before
 * this was written. The records are Atari's own and the ROM mutates
 * them in place, so both sides write the same bytes; and they actually
 * move, which is the half that keeps catching routines out - all 20
 * calls from frame 1341 changed the first record, with three records
 * live. A count of zero or a stationary object would have made this
 * another comparison that cannot fail.
 *
 * COLLAPSED TO A TAIL JUMP. The two addresses were a struct here for 53
 * cycles of wrapper, and board.c's board_bobj spelled the same two
 * through B_BOBJ and B_F3E2. sis_18dca reads them in place. */

__attribute__((section(".rom3_shim"))) void rom3_18dca(void)
{
    sis_18dca();
}

/* $28608: add a delta into a slot's +$BC long and request its score
 * upload.
 *
 * Seven instructions, two stack arguments, and the one address it does
 * not take is the request byte - $40039C, now sis_score_request, whose
 * bit it picks from the slot's own +$19. $28624 reads that byte as the
 * request to upload, so the two routines meet on this cell.
 *
 * BOTH WITNESSES ARE LIVE, which is unusually good and was measured
 * first. Thirty calls from frame 420, not one with a zero delta: the
 * accumulator climbs $0, $A, $14, $1E, $28 and on, so the addition is
 * plainly visible. And the flag byte reads $0 before each call, so the
 * OR is observable too rather than saturating after the first.
 *
 * The port masks the shift with $3F, which is what the 68010 does with
 * a register shift count anyway, so an index above 63 wraps the same
 * way in both. */
__attribute__((section(".rom3_shim"))) void rom3_28608(uint32_t slot,
                                                       int32_t delta)
{
    sis_accum((struct sis_player_rec *)(void *)ROM3_SLOT(slot), delta,
              SIS_SCORE_REQUEST_ADDR);
}

/* $253BC: snapshot a slot's position-derived work fields.
 *
 * THE CHEAPEST SHIM IN THE FILE: one stack argument, no context, and
 * no address of any kind. Everything it reads and writes is an offset
 * inside the slot the caller handed it, so there is nothing for the
 * map to name and nothing for a shim to supply - the first routine
 * taken that needed neither.
 *
 * It does nothing at all when the slot's +$36 byte is set, which would
 * have made it unverifiable; measured first, the gate was open on all
 * 40 calls from frame 378 and 25 of them changed a field, with the
 * tile coordinate stepping $11 to $12. Even an unchanged call still
 * recomputes the coordinates from the position longs, so a wrong shift
 * shows up whether or not the result moved. */
__attribute__((section(".rom3_shim"))) void rom3_253bc(uint32_t slot)
{
    sis_syncpos(ROM3_SLOT(slot));
}

/* $1BB50: split the published point into tile indices and sub-tiles.
 *
 * Zero arguments, and the one thing the shim supplies is the base of
 * the quantize block, which src/dchain.h has described all along: the
 * publish words at +$10 and +$12 in, the tile indices at +$16 and
 * +$18, the sub-tiles at +$1E and +$20, and the slope flag at +$22
 * out. sis_quantize names that base now, and board.c reaches its two
 * publish words as offsets of it rather than as literals four of its
 * contexts repeat.
 *
 * Measured before the shim: 29 of 40 calls from frame 374 left the
 * block different from the call before, so the outputs move even while
 * the input point sits still - the first call of each frame answers
 * $FFFF where the later ones answer $11. Whatever drives that is the
 * same on both sides, and it is the outputs this compares. */
__attribute__((section(".rom3_shim"))) void rom3_1bb50(void)
{
    sis_pubsplit();
}

/* $12D6E: the first drive record with a clear +$18 byte, or -1.
 *
 * THE ROUTINE THAT PROVES SIS_PLACE. This one could not be substituted
 * at all before: sis_freescan sits in .text.setup, a named section
 * -ffunction-sections cannot split, so --gc-sections had to keep the
 * whole group and the link failed on fifteen symbols the group
 * references - the BIOS model among them, which the genuine machine
 * has in silicon. With the placement defined away for this build it
 * gets its own section and comes in alone.
 *
 * READS ONLY, so D0 is the entire witness and there is no written
 * region. That is sound because the answer is the routine's own: the
 * ROM computes it and returns it. And it moves - nine calls from frame
 * 371 gave nine different record pointers, walking $400A9C, $400AF2,
 * $400B48 and up as records fill.
 *
 * Zero arguments; the table is an instruction literal, sis_drivetab in
 * the map. `mem` is a field of this context rather than an argument,
 * which is why the struct carries ROM3_MEM. */

__attribute__((section(".rom3_shim"))) int32_t rom3_12d6e(void)
{
    return sis_freescan(SIS_DRIVETAB_ADDR);
}

/* $26B10: copy 32 words into the color RAM base.
 *
 * THE SHIM RE-SPECIALISES, as $26B66's does. The ROM has both
 * addresses as instruction literals - $B00000 and $1FBD0 - where the
 * port takes a context, which is the right shape for our code and the
 * wrong one for being called by Atari's. The handoff lists this
 * routine among the specialised ones for exactly that reason.
 *
 * Gated behind .text.setup until SIS_PLACE, like $12D6E.
 *
 * THE COPY IS OBSERVABLE, which a fixed-source copy need not be: its
 * destination would normally already hold the table and a port writing
 * nothing would agree, the way $121A6's clear agrees over already-zero
 * memory. Measured instead - the destination is all zero on the way in
 * and holds the table on the way out, because $121A6 clears that base
 * immediately before. So the one call in the window is a real one. */
/* rom3_tabtail is gone: sis_tabtail reads SIS_PALETTE_ADDR and
 * SIS_PALTAB_ADDR itself now, which is where $26B10 has them as
 * immediates, so this went from pea/jsr/addq/rts to one jmp. */
__attribute__((section(".rom3_shim"))) void rom3_26b10(void)
{
    sis_tabtail();
}

/* $1C61E: interpolate a 25-word table, the argument's top six bits
 * picking the entry and its low ten the fraction.
 *
 * A PURE FUNCTION like $1B5A6, and the second one here: no memory
 * written, one argument in, one answer out, so D0 is the whole
 * comparison. The only thing the shim supplies is the table, now
 * sis_interptab.
 *
 * THE ANSWER MOVES, which is what makes a read-only routine worth
 * comparing: 42 distinct answers over 60 calls, measured before the
 * shim was written. $1B5A6 needed the same check for the same reason.
 *
 * Three readings the comparison pins, all of them easy to port wrong
 * and all stated in slots.h: the shift is LOGICAL, so $8000 indexes
 * near the top of the range rather than below its bottom - observed,
 * it lands on idx 20 - the bias is SIGNED, and the delta is a WORD
 * subtract so a pair straddling the 16-bit wrap gives a wrapped
 * difference. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1c61e(int32_t v)
{
    return sis_1c61e(SIS_INTERPTAB_ADDR, (int16_t)v);
}

/* $1A80A: do two boxes overlap?
 *
 * Two stack arguments, both addresses the ROM hands over, and nothing
 * else: no context, no map cell, no written region. The answer is the
 * whole of it.
 *
 * A PREDICATE NEEDS BOTH VERDICTS, which is its own kind of vacuous
 * check and was measured first: 60 calls from frame 1018 gave 2
 * overlapping and 58 not. The yes is rare but real, so a port that
 * always answered no would agree on 58 calls and differ on 2 - and the
 * arguments move as well, which is the rest of the comparison. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1a80a(uint32_t a,
                                                          uint32_t b)
{
    /* The ROM hands over two record ADDRESSES on the stack, so the
     * conversion the body used to do happens here. SIS_AT is nothing
     * on a board. */
    return sis_boxover(SIS_AT(a), SIS_AT(b));
}

/* $1A7A8: one bubble pass over the display queue, the sort $26F3E runs
 * three times. Its compare is $1A80A, which is already substituted
 * above, so this makes both halves of the pass ours.
 *
 * BORN AS A JUMP rather than collapsed later, which is the first
 * substitution written that way. The ROM passes ONLY the pass index -
 * diff_1a7a8.rhai plants it as [1], [2] and [3] - and reaches the queue
 * at $4003BC and the compare table at $1F0E2 absolutely. sis_sort_by
 * took all three as parameters because the port predates the map; it
 * reads the two cells itself now, so this shim has nothing to marshal.
 *
 * THE LIST IS WHAT MAKES THE ROW BITE, and it was measured before the
 * warmup was chosen. The queue is uninitialised before frame 360, holds
 * ONE entry from 420 to 960 - a one-entry list sorts to itself whatever
 * the compare says, which is why this routine was shelved once - and
 * three from 1020, reordering [0,1,2] to [1,0,2] by 1320 and to
 * [2,1,0] by 1380. tests/phosphor/probe_dlist.rhai is that measurement.
 *
 * AND IT HAS NO ROW, for a reason that took a row to find. Written
 * with warmup 1280, eleven triples agreed and then calls 33 to 36
 * differed: identical queue in - [0,1,2,FF...] - with the ROM leaving
 * it and ours swapping to [1,0,2,FF...].
 *
 * THAT IS PHASE, NOT DIRECTION, and probe_sortrec.rhai settles it. At
 * frame 1318 both sets hold the same queue and the same record
 * ADDRESSES, and two box words of id 0 differ by exactly THREE - the
 * drift signature $1B12A's row note already describes, where the
 * marble has moved three units because our cycle counts differ and
 * attract is free-running with nothing to resynchronise it. A sort
 * comparing boxes three units apart decides differently at the
 * touching boundary, which is where ids 0 and 1 sit: that is why
 * eleven far-apart triples agree, four boundary ones differ, and it
 * settles again after.
 *
 * NO WITNESS CAN FIX IT. The decision rests on records TWO
 * INDIRECTIONS away - the queue byte, its $1F0E2 entry, then the box
 * words - and `inputs` takes a fixed address and a length, so it
 * cannot follow a pointer. The drift is invisible as an input and
 * surfaces as a wrong-looking output. An earlier warmup does not help
 * either: the window where the list is still ordered is the window
 * where the passes do nothing.
 *
 * WHAT GATES IT INSTEAD. diff_1a7a8.rhai plants the state on the board
 * and pins the direction both ways, at the touching boundary, on
 * overlapping boxes and across the three-pass sequence, where no drift
 * can exist. test_olist.c pins the measured orders. And the motion
 * object display order was checked in the running game on this build,
 * which is what the row was reaching for. */
__attribute__((section(".rom3_shim"))) void rom3_1a7a8(int32_t pass)
{
    sis_sort_by(pass);
}

/* $13ADE: lay eight particles around a ring.
 *
 * THE BIGGEST ROUTINE SUBSTITUTED SO FAR at 602 bytes, which is the
 * reason to take it: the call boundary that dominates the small ones -
 * $1A80A's 72 cycles, $28608's 148 - is noise against a body this
 * size, so the ratio measures the port rather than the shim.
 *
 * One stack argument, the record, and two ROM tables the shim
 * supplies. sis_sinetab is the quadrant the ring folds through and
 * sis_ringoffs the per-particle offsets.
 *
 * MEASURED BEFORE THE SHIM, and this one needed no persuading: all 40
 * calls from frame 604 changed the record. The first shows the
 * reseed slots.h documents - a +$57 byte of $64 is a REQUEST, not a
 * count, and became $30 then $2F on the decrement - and the crossed
 * output arrays at +$38 and +$A4 moved on every call after it.
 *
 * The answer was 0 on all 40, since it is 1 only when the decrement
 * leaves zero and that takes $30 calls. It is still a real return
 * value, so the comparison keeps it; the record is what carries the
 * weight here.
 *
 * COLLAPSED TO A TAIL JUMP. The context was a base and two ROM tables
 * that the map already named - the sine table sis_orient also reads and
 * the ring offsets - so pushing it was 77 cycles of wrapper for nothing
 * the routine could not read itself. sis_ring_step has no caller in the
 * port at all, so the signature change touched only its host fixture. */
__attribute__((section(".rom3_shim"))) int32_t rom3_13ade(uint32_t rec)
{
    /* SIS_AT ONCE, HERE. On the board this is a cast and costs
     * nothing; the routine then works in named fields rather than
     * byte offsets. Through `void *` because -Wcast-align cannot see
     * that a work-RAM record is word-aligned, which is the same hop
     * src/collide.c takes for the marble records. */
    return sis_ring_step(SIS_AS(struct sis_player_rec, rec));
}

/* $13D38: the particle TRAIL, $13ADE's sibling, ported as
 * sis_trail_step. One stack argument and a word answer, exactly like the
 * ring.
 *
 * ONE CALL SITE IN THE WHOLE CARTRIDGE, and knowing which one is what
 * made the effects row below possible. get_xrefs_to answers $25648
 * alone, inside $253EC - the per-record mode dispatcher, which switches
 * on the mode byte at +$1A. Case $0A calls this; case 4 and case $0B
 * call $13ADE. When this one answers nonzero the dispatcher looks the
 * target slot up in sis_drivetab, plants a script into it, plays two
 * sounds, then sets the record's mode to 4 and its countdown to $65 -
 * which is SIS_PARTICLE_REQ_SHORT, the ring's short request. So the
 * trail runs FIRST and hands off to the ring: the marble streams into
 * whatever ate it, then re-forms. src/collide.c is what starts it, on
 * contact with a drive record of flavor $0B or $0D, writing mode $0A,
 * countdown $20 and the record's index into cls.
 *
 * TWO ARGUMENTS AND THE SECOND IS A MAP CONSTANT. sis_drivetab's address
 * is an instruction immediate in Atari's routine, so the shim supplies
 * it the way rom3_28608 supplies sis_accum's score cell. src/particles.h
 * records why it is a parameter at all rather than read through SIS_AT
 * the way the ring's two tables are.
 *
 * 3487 CYCLES TO 2663, 0.76x, from cycles_planted's armed row rather
 * than check-cycles - ab_cycles pairs two machines by call index and
 * neither of them ever enters this. The ring measured 0.77x on the same
 * gate, which is the sibling agreeing with the sibling.
 *
 * -O2 WAS TRIED AND REJECTED, measured both ways so nobody has to run it
 * again: 2663 cycles against 2693, 30 cycles or 1.1%, for 70 bytes of
 * the routine (396 to 466) and the same 70 on the image. The Makefile's
 * own note at CFLAGS is that -O2 filled 122K of a 128K cartridge, so a
 * 1.1% gain does not buy its bytes here. -Os stays. */
__attribute__((section(".rom3_shim"))) int32_t rom3_13d38(uint32_t rec)
{
    return sis_trail_step(SIS_AS(struct sis_player_rec, rec),
                          SIS_AT(SIS_DRIVETAB_ADDR));
}

/* $1C014: rebuild a marble's orientation from its velocity.
 *
 * 1546 bytes, the biggest routine substituted, and the first whose
 * CONTEXT had never been wired: tests/test_t6g.c zeroes the struct and
 * sets only `mem`, so every address below is measured here for the
 * first time rather than carried over from a caller that already knew
 * it.
 *
 * ONE STACK ARGUMENT, the slot, and no answer - `moveal %fp@(8),%a2` at
 * the entry and an `rts` at $1C61C that sets nothing. The two tables
 * are long immediates at $1C5D4 and $1C5F4, and sis_sinetab is the same
 * quadrant $13ADE folds through, loaded into a3 at $1C020.
 *
 * `state` IS A CELL, NOT A CONSTANT, and it is THE LEVEL. Our port
 * spells it as an int the caller supplies, but the ROM reads it:
 * `moveq #4,%d0` then `cmpw sis_level,%d0` at $1C08C and again at
 * $1C1BC - which is asking "is this level 5", not a tilt mode. So the shim
 * reads the word per call, which is why the context is .bss and
 * assigned here rather than a const initialiser - and rom3.ld forbids
 * the initialised writable object that the other spelling would need.
 *
 * `etable` is sis_interptab because sis_table_lookup and sis_1c61e are
 * ONE routine in two spellings - index (x >> 10) less twelve, blended
 * on the low ten bits - and the ROM reaches it the other way about,
 * calling $1C61E at $1C125 and $1C3AF. Both of those call sites are
 * already redirected, so Atari's orientation routine has been calling
 * our interpolator; this makes both halves ours.
 *
 * 0.91x AGAINST THE ROM, not the 0.73x its own commit message claims.
 * That number came from ab_cycles before it paired calls by index, and
 * 0.73x is the best of the twelve rather than the typical one: the
 * routine costs between 9259 and 15329 cycles on the ROM depending on
 * how much of the orientation it rebuilds, so min over min flattered
 * it. The per-call range is 0.73x to 0.91x. A commit message cannot be
 * corrected, so the number lives here.
 *
 * COLLAPSED TO A TAIL JUMP, and it was the most expensive wrapper in
 * the table that could be. This shim BUILT A SIX-FIELD CONTEXT IN BSS
 * AT EVERY CALL - five stores, plus the level word read as two bytes
 * and widened through A1 - for a measured 297 cycles against the 12 a
 * jump costs. None of it was ever a cost of the routine: four fields
 * were map constants the port can read itself, `mem` was the zero base
 * that makes those reads absolute, and the level word is at $400394
 * where sis_orient now reads it. The .bss note above is why it was
 * assigned per call rather than initialised, and it is moot now that
 * there is nothing to assign. */
__attribute__((section(".rom3_shim"))) void rom3_1c014(uint32_t slot)
{
    sis_orient((struct sis_player_rec *)(void *)ROM3_SLOT(slot));
}

/* $1B12A: write a record's six extent words from its type byte.
 *
 * SUBSTITUTED THROUGH sis_extents, which is the port that reads these
 * tables the way a BOARD does: a table entry holds an absolute address
 * and the port chases it as a pointer, which is exact here and is why
 * the host test can only reach the unchased paths. The repo's other
 * port of this routine, sis_hitbox, resolves through a `mem` base so
 * that every path is host-testable - two readers of one routine, and
 * the differential wants the board's.
 *
 * SEVEN TABLES AND TWO RECORD BASES, which is the nine absolute
 * operands a sweep of $1B12A finds. Six are new cells measured as a
 * chain: each table ends where the next begins, and so do the record
 * arrays they point at, with sis_drivetab's independently measured 100
 * bytes landing exactly on sis_extab_t0e.
 *
 * THE ROW RECORDS CANNOT BE THEIR OWN CELL. They sit inside sis_cells,
 * which the map already names and will not let a second cell overlap,
 * so the base is spelled as the offset it is. $401650 is where
 * sis_extab_t0e's records end, and the ROM reads four past it -
 * $1B272 shifts the index left four and reads `%a1@(4)` - so the port
 * carries $401654 and reads +2 again for the third word. */

__attribute__((section(".rom3_shim"))) void rom3_1b12a(uint32_t rec)
{
    /* FROM THE INTEGER, not through ROM3_SLOT, and the difference is a
     * diagnostic rather than an address: casting a uint8_t * to a
     * record pointer raises its alignment requirement and -Wcast-align
     * says so, which display.c answers with a pragma. An integer-to-
     * pointer cast makes the same pointer and asserts nothing about
     * where it came from. The records are word-aligned because the ROM
     * reads words out of them. */
    sis_extents((struct sis_extent_head *)(uintptr_t)rec);
}

/* $1C676: derive the directional support flags and heights from the
 * extent table into the display block.
 *
 * A LEAF AND A PURE ADDRESS CALCULATION: no arguments, no answer, no
 * callees, and `make callsites` says one JSR at $0122C6 with the entry
 * patchable. The ROM reaches both blocks absolutely - Ghidra shows
 * thirty-five DAT_ references and no base register - so the two
 * addresses are the whole of what this shim supplies.
 *
 * `ext` IS INSIDE sis_cells, the last thirty-two bytes of it: the
 * sixteen extent words the display builder leaves at the top of the
 * cell block, $401C28 through $401C46. Spelled as an offset of the
 * cell rather than named, which is what tools/memmap.py asks for when
 * a region is a part of a named one.
 *
 * `disp` is the support block itself. That cell was new, and its
 * base is what this substitution cost: the old sis_pubblock claimed a
 * base $16 low and overlapped the very heights this routine writes. */
__attribute__((section(".rom3_shim"))) void rom3_1c676(void)
{
    sis_supflags();
}

/* $1CC62: the ground height under the marble.
 *
 * ONE STACK ARGUMENT and an answer in D0, which is the shape this
 * table likes best: `char param_1` at $1CC66 is the rebuild flag, and
 * the long the routine returns is a 16.16 height. 20 call sites, the
 * most of any candidate left.
 *
 * THE ANSWER MOVES AND BOTH ARMS FIRE, measured before the row was
 * written rather than after: 120 calls from frame 370 gave 34 distinct
 * answers, and the $4006A2 flag that picks which pair of extent words
 * to subtract was 0 on 46 of them and 1 on 74. That is the check
 * $1C676 failed.
 *
 * REBUILD IS ALWAYS 0 IN ATTRACT, all 120 of them, so sis_rcaba never
 * runs in the compared window - and it is wired here anyway, because
 * the ROM's own callers pass 1 in a played game and a context of zeros
 * would take that path somewhere wrong. Its eight fields are measured
 * the same way the other thirteen are; board_rsp.c carries the same
 * values with the ROM address each was read at.
 *
 * Twenty-one fields and no new addresses: every one of them is a cell
 * this map already names, or an offset into one. The four extent words
 * are sis_cells + $118C's table, which $1C676 reads too. */
/* rom3_rsp IS GONE AND sis_board_respawn TOOK ITS PLACE. It held
 * twenty-one of the struct's forty-nine fields, board_19baa carried
 * all forty-nine, and where the two overlapped they AGREED - checked
 * field by field. One address in two files is the disease memmap.py
 * describes, so boardrespawn.c holds the one object both images link.
 *
 * SIZE-NEUTRAL, which is the thing that looked like an objection and
 * was not: the "subset" was the whole 528-byte struct with 28 members
 * left zero. Those 28 are real addresses here now for the first time,
 * and they are inert - a zero field READ as an address would have
 * faulted, and nothing faults, so none is on this path. */

__attribute__((section(".rom3_shim"))) int32_t rom3_1cc62(int32_t rebuild)
{
    /* The ROM reads the LOW BYTE of the stack long - `char param_1` -
     * so a caller that left rubbish in the upper three bytes still
     * takes the no-rebuild path when the byte is zero. */
    return sis_rground((int)(rebuild & 0xFF));
}

/* $13334: publish a slot's request and its packed screen pair.
 *
 * ONE STACK ARGUMENT, the slot, and no answer - `int param_1` at
 * $13338 and a void return. 4 call sites, all JSR, entry patchable.
 *
 * ITS CLOSURE BRINGS $1D06A, which attract never calls: sis_emitpen
 * runs only when the slot's +$1F is 6. Its thirteen tables were read
 * off $1D06A's own instructions before this shim existed, and every
 * one is an ADDRESS rather than a pointer cell - the check sis_rcaba
 * did not get, which cost a whole class of enemies. sis_qpush, the
 * other callee, has been on a board since $26B66.
 *
 * Every address here is a map cell or an offset into one. `disp` is
 * the publish family's base, $16 into the support block, which means
 * nothing except that it is where that family counts from. */

__attribute__((section(".rom3_shim"))) void rom3_13334(uint32_t slot)
{
    sis_pubreq((struct sis_drive_rec *)(void *)ROM3_SLOT(slot));
}

/* $261BC: rescale a slot's velocity pair, and bleed a player's into
 * the score counter.
 *
 * TWO STACK ARGUMENTS - the slot and the threshold - and no answer.
 * LEAF-COMPLETE rather than a leaf: its one callee is $28608, which
 * has been on a board since it was substituted, so nothing new runs
 * here but this routine.
 *
 * `primary` IS DERIVED, NOT SUPPLIED. $261D4 tests the slot pointer
 * against $400018 and $4000FA - the two player bases - and only then
 * touches the +$C4 counter. Our port takes that as a parameter
 * because a port handed a bare pointer cannot know those addresses;
 * the shim does, so it makes the ROM's own comparison. A shim that
 * passed a constant would be right for one slot and wrong for the
 * other, which is the kind of thing that hides until a second player
 * joins. */
__attribute__((section(".rom3_shim"))) void rom3_261bc(uint32_t slot,
                                                       int32_t thresh)
{
    int primary = slot == SIS_SLOTS_ADDR ||
                  slot == SIS_SLOTS_ADDR + 0xE2u;

    sis_rescale((struct sis_rec_head *)(void *)ROM3_SLOT(slot),
                SIS_RESCALE_CURVE_ADDR, primary,
                (uint32_t)thresh, SIS_SCORE_REQUEST_ADDR);
}

/* $1A668: decode one tile's 36 words out of a packed bitstream.
 *
 * THREE STACK ARGUMENTS AND NO ANSWER, read straight off the prologue:
 * nine registers go down in the movem at $1A668, so the frame is $24
 * of saves plus the return address and the three longs land at
 * $28/$2C/$30 - dest, bits, pen. 4 call sites, all JSR, entry
 * patchable.
 *
 * THE TWO TABLES ARE NOT ARGUMENTS, however the frame reads. The leas
 * at $1A678 and $1A67E load them absolutely, and the stack past the
 * three longs is the caller's own locals - so a shim that took them
 * from the frame would be reading whatever the caller happened to
 * spill. They are map cells, and both fall inside the $1D35F-$251DD
 * run our own cartridge incbins, so this reads the same bytes either
 * way.
 *
 * `d6` IS LOCAL AND DISCARDED, and the ROM agrees. The accumulator our
 * port threads through a pointer is D6, which $1A668 SAVES AND RESTORES
 * - it is in the movem at both ends - so the increments never reach the
 * caller. $16F6C does not touch D6 at all, saving D2-D5, A2 and A3 and
 * nothing else, so across its 32 calls the register holds whatever an
 * ancestor left there. At the first live call that is $00000002, read
 * out of the register file at the breakpoint.
 *
 * SO THE SEED IS A DEAD INPUT, measured rather than assumed. Atari's
 * decoder reads D6 before writing it whenever a code is an increment
 * run with no literal before it, which would make the output depend on
 * an uninitialised register - and the port starts from zero instead.
 * Seeding 1 here changes nothing across all 32 calls, so no live
 * stream takes that path: every one primes the accumulator through a
 * literal first. That is what our port assumed and diff_1a668 could
 * only pin on streams the port itself chose.
 *
 * The seed is therefore the one dimension of this routine the row
 * cannot witness, and it stays zero because zero is what the
 * differential and the cross-model are written against. */
__attribute__((section(".rom3_shim"))) void rom3_1a668(uint32_t dest,
                                                       uint32_t bits,
                                                       uint32_t pen)
{
    int d6 = 0;

    sis_decode_tile((uint16_t *)(uintptr_t)dest, ROM3_SLOT(bits),
                    ROM3_SLOT(pen), ROM3_SLOT(SIS_TILEWORD_ADDR),
                    ROM3_SLOT(SIS_TILERUN_ADDR), &d6);
}

/* $177F8: the ground probe. Answer a lane and row's height, or zero
 * where there is no ground to stand on.
 *
 * THREE STACK ARGUMENTS AND ONLY THEIR LOW WORDS. Four registers go
 * down in the movem, so the longs land at $14/$18/$1C - and the
 * routine reads each as a WORD, at $16, $1A and $1E. A caller that
 * leaves rubbish in the upper halves gets the same answer, which is
 * why the shim takes longs and narrows them itself.
 *
 * LEAF-COMPLETE: it calls nothing at all.
 *
 * THE TWO POINTER CELLS ARE THE WHOLE RISK HERE, and both are the
 * class that has cost us a bug apiece. `desc` is DOUBLY indirect -
 * $17800 is `movea.l ($400474).l,A0` and the height base is then
 * `at_u32(a0)`, a second dereference, the shape $13334's +$3E had.
 * `map` is $40065A, the very cell whose misreading as a table base
 * took out a class of enemies: $1788C reaches the tile through the
 * VALUE there. Our port dereferences both; the substitution is what
 * says so against the real game.
 *
 * sis_probebias READS ZERO THROUGHOUT ATTRACT, so every live call
 * arrives with direction and row unbiased and the four-direction
 * fan-out is exercised only through `dir`. Noted in the map cell.
 *
 * THE FIRST SHIM COLLAPSED ON PURPOSE, and the template for the rest.
 * It carried a struct of the eleven addresses above and narrowed the
 * three arguments, so it re-pushed four longs to call across a
 * translation unit: 135 cycles of wrapper on a 531-cycle routine,
 * measured by the body/wrapper split, against the 12 a `jmp` costs.
 * The struct is gone - sis_177f8 reads those cells out of the map the
 * way sis_palclear does - and the arguments are longs that narrow
 * inside, so the signatures line up and this is one instruction.
 *
 * THE RETURN TYPE IS int16_t AND THAT IS DELIBERATE. It was int32_t,
 * which made GCC sign-extend D0 into an `ext.l` the ROM does not do;
 * $177F8 computes a word and leaves the upper half alone. Matching the
 * port's own type both removes the extend and leaves the shim with
 * nothing to do but jump. */
__attribute__((section(".rom3_shim"))) int16_t rom3_177f8(int32_t lane,
                                                          int32_t row,
                                                          int32_t dir)
{
    return sis_177f8(lane, row, dir);
}

/* $1CABA: rebuild the four corner extents over the terrain tables.
 *
 * NO ARGUMENTS AT ALL - `void` in and out. Ten registers go down in the
 * movem and then every address is an immediate: $401C28 into A5,
 * $400474 into A0, $1ED62 into A2. Nothing is read off the frame, so
 * the shim has nothing to marshal and compiles to pea/jsr/addq/rts.
 *
 * IT REUSES sis_board_respawn AND ADDS NO WIRING. Every field it needs
 * already in the struct $1CC62 was given, and the prologue's own
 * immediates confirm the three that are checkable by eye: $400474 is
 * .pib, $1ED62 is .ed62, and $401C28 is .outb, which is sis_cells plus
 * $118C.
 *
 * THIS IS WHAT PUTS sis_rcaba ON HARDWARE AT LAST. The note above
 * rom3_1cc62 says it plainly - rebuild is 0 on all 120 attract calls,
 * so $1CC62's row wires this routine and never runs it. Nothing in the
 * compared window has executed sis_rcaba until now, which matters more
 * here than it would elsewhere: its `t65a` was read as a table base
 * when $40065A holds a POINTER, and that misreading cost a whole class
 * of enemies until the live game disagreed with it. The fix has been
 * guarded by a host fixture and nothing else. */
__attribute__((section(".rom3_shim"))) void rom3_1caba(void)
{
    sis_rcaba();
}

/* $1216A: the cartridge's SECOND copy of absolute-value-of-a-long.
 *
 * Four instructions - move.l (4,SP),D0; bpl; neg.l D0; rts - against
 * $1B5A6's six, which spends a tst.l, a bge and a nop to the same end.
 * sis_abs32 has always answered for both; see the note at sis_turnvel
 * in src/slots.h. So this shim is the same bare `jmp` rom3_1b5a6
 * compiles to, and the substitution adds no C whatever: only the
 * redirect of two more call sites, $11B18 and $1CD00.
 *
 * IT HAS NO ROW, AND THE ATTEMPT IS WHY. $1216A is entered by exactly
 * one recorded session on hand - the high-score movie, 40 times from
 * frame 5674 - and by neither attract nor the tracked movie, which
 * reaches its caller $11B18 without reaching it. So a row was written
 * against that movie, warmup 5650, and it failed one-sidedly: the
 * control reached $1216A 60 times by frame 6264 and the substituted
 * run never reached the shim at all.
 *
 * THE CAUSE IS DRIFT, AND IT WAS ISOLATED RATHER THAN ASSUMED. The
 * first attempt used a movie recorded on OUR build, which would have
 * explained a one-sided miss by itself; re-recorded against the Atari
 * ROMs so the control replays faithfully, the row failed the same way.
 * Then the same movie was pointed at an EARLY routine - $1B5A6 at
 * frame 939, already substituted, so no new code was involved - and
 * the two runs disagreed on their very first paired call, the control
 * passing $FFFEA748 where ours passed $FFFE598B. Different arguments,
 * not a different answer.
 *
 * A MOVIE ONLY REPLAYS ON THE ATARI ROMS. Ours diverges from the
 * recording from the start, because replay is open-loop and our
 * routines cost different cycles, so a played game with a marble in
 * motion turns that into different decisions - where attract, reading
 * no control, absorbs it. ab_sub's `movie` option is therefore for
 * reach in principle and unusable in practice; no row uses it, and
 * this is the measurement of why. Movies earn their keep in the
 * reachability census and in differentials, which plant a call at a
 * state they control rather than replaying into one.
 *
 * SO THE BEHAVIOUR IS GATED AND THE REDIRECT IS NOT. sis_abs32 is
 * compared sixty times a run through $1B5A6, which is the identical
 * code path; what no gate covers is whether the patch at THIS entry
 * and its two call sites is right, and that rests on
 * tools/substitute.py, which thirty other routines exercise on every
 * build and which verifies the image against the BIOS checksum loop
 * either side of the patch.
 *
 * A row would not have passed vacuously, at least: ab_sub throws "the
 * control never reached $X" rather than reporting zero calls agreed,
 * so the absence here is a deliberate omission and not a hole that
 * could hide. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1216a(int32_t v)
{
    return sis_abs32(v);
}

/* $28468: THE DIAGNOSTIC MODE'S INPUT HANDLER, reached only with the
 * service switch held.
 *
 * Found by auditing the diag movie rather than by reading the source,
 * and the two disagree. The port calls it the tilt accumulator and its
 * arithmetic reads that way - two trackball deltas rotated into a
 * diagonal pair - but the census says it is entered in NO other
 * session: 40-plus times from frame 47 of the diagnostic recording,
 * and never in attract, the two-player game or the recorded game. The
 * cartridge header vectors it at $10042, two entries below the
 * self-test hook at $10054, and what those diagonal deltas move is the
 * operator menu's cursor. The menu's own text is cartridge data the
 * BIOS renders - " Game Difficulty", "VERY EASY" and the rest sit from
 * $249E4, which is also why sis_tilerun's tail reads as ASCII.
 *
 * NO ARGUMENTS, AND THE ANSWER IS A FLAG WORD. Six registers go down
 * in the movem and then every address is an immediate, so the shim
 * marshals nothing. D0 comes back as a word built by CLEARING bits of
 * $F003, which is why `answer` would be safe here: ext.l is not
 * needed because the value never goes negative.
 *
 * THREE SUB-CONTEXTS, none of which was wired for ROM3 before: the
 * debounce ($2893C), the trackball reader ($1AC18) and the effort pick
 * ($180BE). Their cells come from board.c, which already wires all
 * three for the cartridge build, so no address here is new knowledge -
 * only newly named. sis_effortpair's note records the surprise the map
 * found on the way: this routine's two accumulators are not its own,
 * they are sis_gdelta_0 and sis_gdelta_1, the words $1CC62 takes
 * as g6a4 and g6a6.
 *
 * IT HAS A ROW, AND IT IS THE ONLY ONE A RECORDING DRIVES. The first
 * reading here was that no movie can drive an A/B row, from $1216A's
 * failure and from $1B5A6 disagreeing on arguments 939 frames into the
 * high-score recording. That was the wrong generalisation: what
 * decides it is whether the session AMPLIFIES the drift our different
 * cycle costs introduce, and a menu does not. The diagnostic movie
 * replays identically on both builds and all 60 calls agree.
 *
 * THE ROW'S WINDOW DECIDED WHAT IT COULD SEE. Warmed up at 40 it took
 * its sixty calls from frame 47, during the boot, where
 * sis_effortpair reads zero and the rotation, the snap and the wrap
 * are no-ops - four of ten breaks caught, and it read as though the
 * trackball half were dead in the menu. It is not: the buttons step
 * between screens and the trackball works within one. Warmed up at
 * 3200 the movie is navigating, and eight of ten are caught with the
 * whole rotation and snap at 60 of 60. Only fold bit 1 and the two
 * wraps' bit pairs are left to diff_28468 and the host tests. */


/* rom3_effort is gone: sis_180be reads those same four cells out of
 * the map itself now, so there is no context left to hand it. */

__attribute__((section(".rom3_shim"))) int32_t rom3_28468(void)
{
    return sis_28468();
}

/* $26196: pick the damping threshold and tail into $261BC.
 *
 * Eleven instructions, and no registers saved - one stack long at
 * (4,SP), a byte test at the slot's +$1A, $40000 or $50000, and a jsr.
 * No new addresses at all: the three arguments our port wants beyond
 * the slot are the same three rom3_261bc already derives, for the same
 * reasons written there.
 *
 * SUBSTITUTING IT TAKES $261BC'S SHIM OFF THE BOARD, because $26196 is
 * its ONLY caller - one xref, from $261B2. Our shim reaches sis_rescale
 * through sis_dampen as a direct call, so rom3_261bc would be entered
 * zero times and that row would find nothing on the substituted side.
 * Its row now watches sis_rescale instead, which is the same move
 * $1ABD4 and $28608 needed when their callers were substituted.
 *
 * COLLAPSED TO A TAIL JUMP. This shim pushed the curve and the request
 * cell as constants and derived `primary` from the slot - two
 * cmpi/seq/neg pairs with D2 saved around them - for 207 cycles of
 * wrapper. All three moved into sis_dampen, which makes the identity
 * test through SIS_AT so it is the ROM's own cmpi.l on a board; the
 * long note there records that every caller already agreed with the
 * derivation, which is what made it safe rather than merely possible. */
__attribute__((section(".rom3_shim"))) void rom3_26196(uint32_t slot)
{
    sis_dampen((struct sis_rec_head *)(void *)ROM3_SLOT(slot));
}

/* $28DEA: the frame pacer, and the widest reach left on the board -
 * SEVENTEEN call sites, entered 79 times in attract from frame 246.
 *
 * Five instructions: clear the VBLANK tick at $400016, spin until the
 * interrupt puts it back, bump the heartbeat at $4003F0, return. No
 * arguments - both cells are immediates - so the shim only supplies
 * the two pointers our port takes.
 *
 * THE HEARTBEAT IS NOT A COUNTER OF OUR CHOOSING. $28788's deadman
 * compares $4003F0 against $4003F2 and reboots the board after 21
 * frames with no change, so a pacer that counted into a private byte
 * would leave the watched cell frozen and reset the machine. board.c
 * records the same thing about its own wiring; the map cell says it
 * where a reader will trip over it.
 *
 * THE WRAPPER IS FREE HERE, uniquely. Every other shim pays for its
 * argument shuffling - see the wrapper-tax issue - but this routine
 * SPINS on a hardware cell, so whatever the shim costs is absorbed by
 * spinning that much less. The pacer takes exactly as long either way,
 * which is also why its cycle ratio means nothing: it measures where
 * in the frame the call landed, not the code.
 *
 * THE ROW SEES THE WAIT TOO, which was not the expectation. The guess
 * here was that only the heartbeat bump could be witnessed - a port
 * that forgot to clear the tick would fall through the spin and still
 * bump the counter identically. It is caught, 59 of 60, and so is
 * dropping the spin outright: the row reads the TICK ON ENTRY, and a
 * pacer that does not wait changes what that cell holds by the time
 * the next call arrives. An input read before the call witnesses the
 * last call's timing. */
__attribute__((section(".rom3_shim"))) void rom3_28dea(void)
{
    sis_frame_wait((volatile uint8_t *)ROM3_SLOT(SIS_TICK_ADDR),
                   (volatile uint8_t *)ROM3_SLOT(SIS_HEARTBEAT_ADDR));
}

/* $12F44: the record controller, two sub-ops and a guard.
 *
 * THREE STACK ARGUMENTS AND NO REGISTERS SAVED, so they sit at
 * (4,SP), (0xB,SP) and (0xC,SP) - and the middle one is a BYTE, sign
 * extended twice (ext.w then ext.l) before it is compared. The shim
 * narrows it the same way, because a caller that leaves rubbish in the
 * upper three bytes still selects by the low one.
 *
 *   sub < 0   nothing at all
 *   sub = 0   plant ptr at rec+$3A, wake the record (+$1A = 3, +$18 = 1)
 *   sub = 1   clear the request IF it names this record, sleep the
 *             record, drop the counter when +$1F is 6, and unqueue
 *             unless +$1E is 1
 *
 * ITS CELLS WERE ALREADY NAMED, THREE OF FOUR. The queue is sis_dlist
 * at $4003BC - the same list $1A7A8 sorts - and the table is sis_idmap
 * at $1F0E2, its compare table. The request is sis_draw_rec, which is
 * $13334's "the slot itself" read here as a record pointer: one
 * global, two readings, and the map now says so. Only the counter at
 * $40075C is new.
 *
 * `mem` DID NOT DROP HERE AT FIRST, and the note called it a deliberate
 * exception: sis_recctl calls sis_unqueue, which has six call sites
 * across dchain.c, respawn.c and slots.c, and refactoring those was
 * more than one substitution should carry. IT STILL IS, and the drop
 * did not need it. sis_unqueue keeps its base and sis_recctl hands it
 * SIS_AT(0), which is that base exactly - a null pointer the offsets
 * make absolute on a board, the image pointer on a host.
 *
 * SO THIS COLLAPSED TOO. The shim pushed four longs and a struct
 * pointer, the base as a literal zero and the sub-op narrowed from a
 * byte through an address register, for 149 cycles of wrapper against a
 * ROM routine of 155: more wrapper than routine. The four cells are
 * read in place and the sub-op narrows inside, so three longs go
 * straight through. */
/* THE SHIM KEEPS THE RAW LONGS, because that is what the ROM pushes:
 * sis_recctl takes the record AND the script as pointers now, so both
 * casts land here, at the one boundary where the numbers are genuinely
 * numbers. A zero script stays null rather than becoming a pointer to
 * address zero, which is the same distinction sub 0 makes inside. */
__attribute__((section(".rom3_shim"))) void rom3_12f44(uint32_t rec,
                                                       int32_t sub,
                                                       uint32_t ptr)
{
    sis_recctl(SIS_AS(struct sis_drive_rec, rec), sub,
               ptr ? (const uint16_t *)(const void *)SIS_AT(ptr) : NULL);
}

/* $1706C: add the slope tilt to a marble's velocity pair.
 *
 * BORN AS A JUMP, the second written that way after $1A7A8, and the
 * cheapest case there is: the ROM passes ONE stack argument, the slot
 * at (8,A6) behind its link.w, and both of the addresses our port used
 * to take are instruction literals - A3 gets $23D40 at $17078 and A2
 * gets $40066A at $1707E. So there was never anything to marshal; the
 * port simply predated the map, as every collapsed shim's did.
 *
 * $23D40 IS A NEW CELL, and its length is the measurement. Eight
 * entries is what the indices want - two sub-tile bytes and each one's
 * complement against 7 - and diff_1706c.rhai's header says eight. It
 * cannot be: $23D4A starts a table of long pointers that $17346 reads
 * at $17360, so five words is what fits, and the descending run of
 * $400 steps ends at $2000 right where that begins. The gates admit
 * indices 0 to 3, index 4 is loaded and discarded, and a sub-tile
 * above that reads into the pointers - which the ROM does, so the port
 * keeps the index unmasked and reads the same bytes.
 *
 * `t0tilt` LEAVES THE CONTEXT, and unlike $1A7A8's `idmap` there was
 * no second reader to worry about: the field had exactly one, this
 * routine, so the precondition's new half - no reader left behind -
 * is satisfied by inspection. `sup.disp` STAYS, because the support
 * and publish families read the same block through it.
 *
 * 705 CYCLES AGAINST 705, body for body, and that took a second
 * reading. The first measured 913 - the worst ratio in the table at
 * 1.29x - because the port read every flag twice and every height
 * once, up front, where the ROM's tst.b/beq reaches NONE of the three
 * reads behind a clear flag. In attract every flag is clear, so all
 * of that was waste on every call. The gates short-circuit now and
 * the body is exact; the 12 cycles over the ROM are the jmp.
 *
 * THE TABLE INDEX IS LIVE OUT OF BOUNDS. The sub-tiles are 2 and 2
 * in attract, so both complements are 5 and every call reads $23D4A,
 * past the words and into the pointers. A C array of the five
 * constants cannot serve that read, which is the answer to why this
 * table stays in ROM like sis_sinetab and sis_idmap rather than
 * moving into the port. */
__attribute__((section(".rom3_shim"))) void rom3_1706c(uint32_t slot)
{
    sis_tilt((struct sis_rec_head *)(void *)ROM3_SLOT(slot));
}

/* $1605C: dispatch on a slot's mode byte. Thirty instructions, one
 * stack argument, no answer.
 *
 *   mode < $20   nothing
 *   mode = $20   step the record by entry 0
 *   mode = $21   nothing
 *   mode = $22   pick the best waypoint, step by what it answers
 *   mode > $22   nothing
 *
 * The ROM sign-extends the byte through an address register and
 * compares with cmpa.w, so a NEGATIVE mode falls out at the first
 * branch - which is why the port reads it as int8_t and asks
 * `0x1F < mode` rather than testing an unsigned byte.
 *
 * BORN AS A JUMP, and it needed no new cell to be. `mem` was the
 * zero base and `eff6` is sis_extab_t1, already in the map and
 * confirmed at the instruction that reads it: `movea.l #0x1eff6,A0`
 * at $15C56, inside $15C46. The context field STAYS - every other
 * reader of `.eff6` still takes it - so only this routine stopped
 * being handed it.
 *
 * NOT A LEAF: it calls $160AE and $15C46, both of them ported and
 * both still Atari's at their own call sites. So this substitution
 * puts THREE of our routines on the path at once, and a defect in
 * any of them surfaces here. Each has its own differential.
 *
 * AND IT HAS NO ROW, the third after $1216A and $1A7A8, for a
 * reason that is about the GAME rather than this routine: attract
 * never enters it. The recorded session that does is a played game,
 * and ab_sub.rhai's note records why one cannot drive a row - replay
 * is open-loop, our cycle costs differ, and a marble in motion turns
 * that into different decisions. The operator recording that CAN
 * drive a row never reaches this code.
 *
 * SO BE EXACT ABOUT WHAT GATES IT. diff_1605c.rhai pins the $20 arm
 * and the three gaps - $1F, $21, $23 - on the board, and it says in
 * its own header that the $22 arm is out of scope: that arm runs
 * $15C46 first, which is diff_15c46's subject, and the advance is
 * diff_160ae's. So the board pins the parts and NOT their
 * composition - that $1605C calls the pick and feeds its answer to
 * the advance as the index. The host vector "modeset quote" is what
 * holds that, and "modeset negative" holds the sign-extended
 * compare, which no vector reached before this commit. */
__attribute__((section(".rom3_shim"))) void rom3_1605c(uint32_t slot)
{
    sis_modeset((struct sis_marble_rec *)(void *)ROM3_SLOT(slot));
}

/* $160AE: step a slot's +$6E record pointer. Eleven instructions,
 * two stack arguments, no answer.
 *
 * It reads the byte at (+$6E) + 2 + idx, sign-extends it, multiplies
 * by six with MULU.W and adds +$72. The multiply being an UNSIGNED
 * WORD one is the whole behavior worth pinning: a negative byte does
 * not step backwards, it steps forward by $FFFA-odd, and diff_160ae's
 * R1 and R2 hold that where the host vector cannot - the host only
 * ever stages a positive byte.
 *
 * BORN AS A JUMP, by making the index int32_t. The ROM is handed a
 * long and reads only the low word at $160B2, so a `uint16_t`
 * parameter made GCC narrow at the CALL instead - the $177F8 pattern,
 * where matching the ROM's own width is what leaves the shim with
 * nothing to do. `mem` went the same way: sis_recadv reaches the
 * record through SIS_AT, so there is no base to push.
 *
 * NO ROW, AND NONE IS POSSIBLE - which is a stronger statement than
 * $1605C's and worth being exact about. $1605C has no row because
 * attract never enters it. This one cannot have one at all: its only
 * callers in the whole cartridge are $1608A and $160A2, both inside
 * $1605C, whose own entry is already a JMP to rom3_1605c. No ROM
 * instruction reaches this entry any more, so there is nothing for
 * ab_sub to pair. Our C is on the path because sis_modeset calls it,
 * not because this patch put it there.
 *
 * SO THE ENTRY PATCH IS THE INVARIANT, NOT A NEW PATH. substitute.py
 * writes it for the reason patch_entry gives - no ROM code runs where
 * ours exists, by construction rather than by enumeration - and it
 * costs six bytes in a routine with $26 before $160D4. What gates the
 * port is diff_160ae's six vectors on the board and the two host rows
 * beside the modeset block. */
__attribute__((section(".rom3_shim"))) void rom3_160ae(uint32_t slot,
                                                       int32_t idx)
{
    sis_recadv((struct sis_marble_rec *)(void *)ROM3_SLOT(slot), idx);
}

/* $15C46: pick the nearest of four waypoints. Eighty-one
 * instructions, one stack argument, an index in D0.
 *
 * It reads a reference position from the record the $1EFF6 pointer
 * table names at the slot's +$7A index, scores four stride-6 records
 * against it, and answers the index of the closest. The score is the
 * octagonal one $14DEC also uses - sixteen times the larger axis plus
 * six times the smaller, in a word - and the two differ only in their
 * reject threshold, $800 here. A scan where nothing beats that
 * answers 0 by FALLING THROUGH rather than by winning, which
 * diff_15c46's W4 holds and W5 pairs with the first-wins rule.
 *
 * BORN AS A JUMP, and neither argument it lost was ever the ROM's.
 * The pointer table is an instruction literal, `movea.l #0x1eff6,A0`
 * at $15C56, and the base was the zero one; both come through SIS_AT
 * in the port now. $1605C's note already cited that instruction as
 * the reason the dispatcher stopped threading `eff6` - this is the
 * routine it was citing, and it now reads the cell where the ROM
 * does.
 *
 * THE RETURN IS int32_t BECAUSE THE ROM EXTENDS. $15D06 answers
 * `move.w A2w,D0w` followed by `ext.l D0`, so the whole long is the
 * answer and $1609E pushes it whole into $160AE. That is the opposite
 * of $177F8, where an int32_t return added an `ext.l` the ROM does
 * not do; the rule is the same one read in both directions - match
 * the width the ROM actually produces.
 *
 * NO ROW, AND NONE IS POSSIBLE, for rom3_160ae's reason exactly: its
 * one caller in the cartridge is $16096, inside $1605C, whose entry
 * is already a JMP to rom3_1605c. The entry patch here is the
 * invariant rather than a new path, and what gates the port is
 * diff_15c46's eight vectors on the board plus the two host rows at
 * the waypick block. */
__attribute__((section(".rom3_shim"))) int32_t rom3_15c46(uint32_t slot)
{
    return sis_waypick((const struct sis_marble_rec *)(const void *)ROM3_SLOT(slot));
}

/* $12DAE: does any live drive record hold the caller's pointer?
 *
 * Twenty-six instructions over 25 records of stride $56, answering 1
 * on the first live record whose +$3A matches the caller's +2 long, or
 * whose +$1F is $0C when that long is zero, and 0 after the twenty
 * fifth. The table is `movea.l #0x400a9c,A1` at $12DB6 and the trip
 * count `cmpi.b #0x19,D1b` at $12DEA: both are the ROM's own, not a
 * caller's.
 *
 * BORN AS A JUMP, and the context it shed is the reason to mention it.
 * sis_ptrmatch took a struct of three - a base, the record and the
 * table - where $12DAE is handed exactly one long. The base was the
 * zero one and the table is already in the map as SIS_DRIVEREC_ADDR, so
 * only the record survives as a parameter and the struct type is gone
 * from slots.h entirely. Its one caller in src/ built that struct on
 * the stack per iteration of sis_transplant's walk, which is now three
 * fewer stores a record.
 *
 * ENTERED 13 TIMES IN ATTRACT from frame 371, which is why this one
 * CAN have a row where $1605C could not: the pointer it is handed and
 * the 25 records it walks are both state the control run and ours
 * agree on at that point. */
/* THE ENTRY IS THE ROM'S OWN, so the shim reads the script out of it
 * rather than being handed one: $12DAE is called with the address of a
 * six-byte list entry, and sis_ptrmatch takes the script now. On the
 * cartridge `e->script` is the four big-endian bytes at +$2 read as the
 * pointer they are, which is what the entry's type says. */
__attribute__((section(".rom3_shim"))) int32_t rom3_12dae(uint32_t rec)
{
    const struct sis_script_entry *e =
        (const struct sis_script_entry *)(const void *)ROM3_SLOT(rec);

    return sis_ptrmatch(e->script);
}

/* $180BE: publish the busier player's effort pair.
 *
 * It sums |+$C6| and |+$C7| for each of the two player slots, signed
 * and in a word, and copies the winner's two bytes to $4006AA and
 * $4006A8 - crossed, the first byte to the higher address. A tie keeps
 * slot 0, because slot 1 wins only on a strict `blt` at $18130.
 *
 * NO ARGUMENTS AT ALL, in or out, which makes this the third shim of
 * that shape after $121A6 and $1CABA. $180BE reads nothing off its
 * frame: $180C2 and $180C8 load $400018 and $4000FA as immediates and
 * the four stores name $4006AA and $4006A8 outright, so every address
 * is a fact about the board rather than something a caller chose.
 *
 * THE CONTEXT IT SHED WAS NEVER WIRED. sis_180be took a struct of five
 * - a base and those four cells - and BOTH of its callers passed it
 * from a field called `eff` that board.c and board_rsp.c never fill:
 * there is no `.eff =` anywhere in either file. So a board arm that
 * reached sis_17f66's two-player branch or sis_28468 would have read
 * four addresses through a null pointer. Dropping the parameter
 * removes the field, the struct type and that hazard together.
 *
 * ITS CALLER IS NOT SUBSTITUTED, which is worth stating against
 * $160AE's note: $18000's `jsr $180BE` sits inside $17F66, and $17F66
 * is still Atari's. So unlike that one, this entry patch puts our C on
 * a path the ROM actually walks - three call sites, plus the entry.
 *
 * AND NO ROW, WHICH WAS MEASURED RATHER THAN ARGUED. Three findings,
 * in the order they corrected each other:
 *
 *   - ATTRACT NEVER ENTERS IT, so `make candidates` does not list the
 *     routine at all. The branch is gated on $400396 at $17FF8.
 *   - THE TWO-PLAYER RECORDING DOES NOT EITHER. Censused over its full
 *     2369 frames, $17F66 fires 8+ times from frame 548 and $180BE
 *     never does - so whatever that word selects, "two players" is not
 *     the reading, and a second recording was not the missing piece.
 *   - THE TRACKED GAME MOVIE DOES: 8+ hits from frame 587. So the row
 *     was written against it and run, and it FAILS ON THE INPUTS. At
 *     call 0 the control reads $FE00 for player 0's pair where ours
 *     reads $0000, and by the sixtieth call the two runs sit two
 *     frames apart, 705 against 703. That is the open-loop drift
 *     ab_sub.rhai's note describes and $1216A hit first; it says
 *     nothing about this port.
 *
 * The row is therefore gone rather than kept green by loosening it. A
 * two-player row would need state pairing, not another recording.
 *
 * SO WHAT GATES IT is diff_180be's five vectors on the board and the
 * host block in test_slots.c, which pins the signed comparison, the
 * tie keeping slot 0, and the crossed destinations. Those vectors now
 * stage at the real $400018 and $4006A8, since there is no context
 * left to point them anywhere else. */
__attribute__((section(".rom3_shim"))) void rom3_180be(void)
{
    sis_180be();
}

/* $18A1E: pack one text record into its display long.
 *
 * Thirty-five instructions, one stack argument, NO CALLS AT ALL - the
 * cleanest leaf in the table. A guard byte of -1 at the record's +$A
 * returns immediately; otherwise the record's first two words go to
 * $400690 and $400692, and the long at +6 is built from their
 * difference plus $88 in the high half and the record's +4 plus
 * $40097E plus $54 less their average in the low.
 *
 * BORN AS A JUMP, and it shed the whole context to get there. All
 * three cells are instruction literals - `movea.l #0x400692,A2` at
 * $18A26, `movea.l #0x400690,A1` at $18A2C, `move.w (0x0040097e).l`
 * at $18A4C - so the struct held nothing the ROM does not carry
 * itself, and $18A22's (0x10,SP) record is the only real argument.
 * `struct sis_textpos` is gone from text.h, and with it a `tpos`
 * member of t6g.h's bundle that NOTHING ever read.
 *
 * THE WRITE-THEN-READ OF THE PAIR IS FAITHFUL, not redundant. The ROM
 * stores both words to the cells and then reads them back out rather
 * than keeping them in registers, so the pair is observable to anyone
 * watching those addresses between the store and the use. The port
 * does the same for that reason. */
__attribute__((section(".rom3_shim"))) void rom3_18a1e(uint32_t rec)
{
    sis_textpos((struct sis_hud_rec *)ROM3_SLOT(rec));
}

/* $26B2A: load one level's table, then the fixed palette tail.
 *
 * Twenty-one instructions: scale the level by $C3 words, add the slice
 * base, copy $C3 words through a pointer table one long per word, then
 * tail into $26B10.
 *
 * BORN AS A JUMP, and the context it shed was the LAST MUTABLE ONE.
 * Both tables are immediates - `movea.l #0x1fc10,A0` at $26B3A and
 * `move.l #0x20534,D1` at $26B44, now SIS_LVLSLICE_ADDR and
 * SIS_LVLTAB_ADDR - so the level is all a caller ever chose, and it
 * traveled as a context FIELD. That is what kept board_lvl non-const
 * and in .bss while every other wiring context sat in ROM. Six of the
 * seven call sites did `t->lvl->level = 0; sis_lvltable(t->lvl);`,
 * which is now `sis_lvltable(0)`; the seventh, in round.c, is the only
 * one that ever passed a level other than zero.
 *
 * ITS CALLEE WAS COLLAPSED FIRST, deliberately. $26B10 is substituted
 * and took a context until 8db6711; with that gone, sis_lvltable had
 * no sub-struct left to carry and the type could go entirely.
 * Bottom-up is why this one is three lines.
 *
 * AND IT RETIRES $26B10'S ROW. The only path to $26B10 in the window
 * was the `jsr $26B10` at $26B5C inside this routine, so our port
 * reaches sis_tabtail as a C call and that shim is entered zero times
 * - ab_sub says exactly that. $160AE and $15C46 went the same way when
 * $1605C was substituted ahead of them. */
__attribute__((section(".rom3_shim"))) void rom3_26b2a(int32_t level)
{
    sis_lvltable(level);
}

/* $28F28: cut a string at its first space, if the space fits.
 *
 * Twenty-five instructions, two stack arguments, no answer. Walk from
 * the string until a space or until the byte counter reaches the
 * limit; if it stopped on a space that is still within the limit, NUL
 * it. A string with no space in range is left exactly as it was.
 *
 * BORN AS A JUMP, and it is the plainest case yet: $28F28 has NO
 * INSTRUCTION LITERALS AT ALL. Both the string and the count come off
 * its frame at $28F2A and $28F2E, so the context's three fields were
 * two of the ROM's arguments plus a base that only the host needs.
 * sis_spcterm walks a pointer from SIS_AT now and the shim marshals
 * nothing.
 *
 * THE COUNTER IS A BYTE READ AS A SIGNED LONG. $28F3C ext.w's and then
 * ext.l's it before `cmp.l D1,D0`, so a limit above $7F ends the walk
 * by the counter going NEGATIVE at $80 rather than by reaching the
 * limit - the port keeps the int8_t for that reason and diff_28f28
 * pins it. */
__attribute__((section(".rom3_shim"))) void rom3_28f28(uint32_t str,
                                                       int32_t n)
{
    sis_spcterm(str, n);
}

/* $10456: reset the two player slots and the cells around them.
 *
 * Forty-three instructions, no arguments, no calls. Per slot it clears
 * +$BC and +$D2, stamps the index at +$19, and sets +$18 to 3 with
 * +$1A to 6 while the index is under the slot count - 0 otherwise -
 * then stamps $FF into the HUD record table. After the pair it sets
 * $4003A4 to -1 and $4003E8 to 1, clears four more cells, derives
 * $400398 from $4003DC masked with $30, and zeroes the three tallies.
 *
 * BORN AS A JUMP, AND NAMING THE CELLS IS WHAT TOOK THE WORK. $1045A
 * loads $400018 as an immediate and all thirteen cells after it are
 * literals too, so the context - the largest left in the port - was
 * entirely ours. Only two of the thirteen were in the map, so eight
 * cells went in first, each sized by the instruction that establishes
 * its width. Two groupings fell out: $4003DC with $4003E0, which
 * together fill the gap between sis_dlist and sis_bobj_count exactly,
 * and the three tallies at $400654, whose span ends where
 * sis_tsearch_bounds begins.
 *
 * AND IT FOUND A BUG THAT HAD BEEN THERE ALL ALONG. The port wrote the
 * HUD table bytes at $40098C and $400998; $104AA is
 * `move.b #-1,(0xa,A0,D0.l)` and the extension word $080A puts them at
 * $400996 and $4009A2. Nothing caught it: diff_10456 drives the ROM
 * entry and has the right pair, while the host vectors staged and
 * asserted at the port's offset - a fixture written from the port
 * agrees with the port. Writing the displacement into a map-cell
 * expression is what made it visible.
 *
 * IT IS ALSO NO LONGER DECLINABLE. machine.c guarded the call on its
 * context being wired and recorded SIS_PEND_10456 when it was not;
 * with nothing to wire there is no state left in which to decline. */
__attribute__((section(".rom3_shim"))) void rom3_10456(void)
{
    sis_slotreset();
}

/* $14966: tick one Marble Muncher.
 *
 * 616 bytes, one stack argument and no answer - `movea.l (0x18,SP),A2`
 * at $1496A after five registers go down, and an rts at $14BCC that
 * sets nothing. One call site, $14950 inside $1493C, so the entry patch
 * is a single JSR.
 *
 * THE BIGGEST CLOSURE SUBSTITUTED, 333 addresses by wirecheck's count,
 * and that is the reason this took wiring rather than a shim. ROM3 does
 * not carry board_rsp.c and must not, so the three contexts below are
 * written here: $1BB08's publish pair, $150D0's pack, and $15148's
 * thirteen fields. sis_board_respawn already serves rom3_1cc62, which
 * is the same sis_rground the chase asks twice, so the 49-field
 * respawn context did not have to be written a second time.
 *
 * THE ARITHMETIC WAS PINNED FIRST, and it had to be. diff_14966's J8
 * only ever staged a target that FAILS the five-part match, so the
 * forty-five instructions behind a success had nothing on them; J11 to
 * J18 went in before this shim and caught a real divergence on the
 * way - `divs.w` leaves its destination alone on overflow where a C
 * `/` truncates. See 2bb5754. $1D06A is the reason for that order: a
 * correct differential sat beside a wrong port for two days because
 * nothing compared them.
 *
 * ITS ROW IS NEARLY VACUOUS AND SAYS SO. 60 calls agree, and all 60
 * return at $1496E's dead-slot test, because ATTRACT HAS NO LIVE
 * MARBLE MUNCHERS. Four teeth tests establish that rather than one:
 * breaking the chase blend, the no-match arm, the sequence advance
 * and the counter bump each PASSES, and only breaking the +$18 test
 * itself fails - on call 0, with the control writing nothing. So the
 * ratio below measures an early exit, the row guards one branch, and
 * the arithmetic's real witness is diff_14966's J11 to J18. That is
 * also why those vectors went in first.
 *
 * NOTHING IS DECLINED NOW, and that is the difference between this
 * and the first attempt. `.d` carried NULL then, which skipped the
 * $25E7C fold a mode of 2 runs; rom3_foe_declined survives as the
 * witness but should never fire, and if it does the field is the first
 * thing to read. `make wirecheck` reports a declined field in a
 * substituted closure as its own tier now, with the distance from the
 * nearest shim, so this is checkable rather than remembered. */
/* `rom3_foepub` STOOD HERE, a struct sis_1bb08 of three cells.
 * sis_1bb08 names all three itself now - they are instruction
 * literals in $1BB08 and $1BB50 - so there is nothing to wire. */

/* The three publish cells are gone - dchain_pkpack reaches them. */
static const struct sis_150d0 rom3_foepack = {
    .sight = &sis_board_sight
};

/* `rom3_foe_declined` AND `rom3_foefold` STOOD HERE, a .bss decline
 * witness and a 33-field struct whose ONE read field was `eef8`.
 * board_rsp.c's note says why at length; the short version is that
 * $1EEF8 is named at $25EE4 and $25EF6, both inside FUN_00025e7c, and
 * declining the pointer that carried it sent Marble Munchers flying
 * past every green differential and cost the $14966 substitution a
 * revert (212e44a). sis_velfold takes a record and a mode now, so there
 * is no context to wire and no decline to witness. */

static const struct sis_foestep rom3_foestep = {
    .slots = SIS_SLOTS_ADDR,
    .count = SIS_NSLOTS_ADDR,
    /* The byte beside the count word, and $15670 reads it as its own
     * literal at $15688 - which is why wirecheck calls it DISPLACED
     * against $15148 and clears at its real consumer. slots.h says it
     * is that word's own low byte. */
    .avail = SIS_NSLOTS_ADDR + 1u,
    .foes = SIS_ACTORREC_ADDR,
    .sdis = SIS_SND_DISABLE_ADDR,
    .slatch = SIS_SND_LATCH_ADDR,
    .lvl = SIS_LEVEL_ADDR,
    .none = 0u, /* sis_waynear ignores it */
    .rsp = &sis_board_respawn
};

static const struct sis_foetick rom3_foetick = {
    .step = &rom3_foestep,
    /* All three were "UNCONFIRMED by harvest" in board_rsp.c and are
     * confirmed by xref now: $2255A has exactly ONE reference in the
     * whole ROM, from $14A60 in this routine, and the save pair is
     * written at $14B74/$14B7C and read back at $14BAA/$14BB2, all
     * four inside it. The pair turned out to live INSIDE
     * the support block, which is how the map found them - an overlapping
     * cell is refused. */
    .tab = SIS_FOEHOP_ADDR,
    .savex = SIS_SAVE_X_ADDR,
    .savey = SIS_SAVE_Y_ADDR,
    .pack = &rom3_foepack
};

__attribute__((section(".rom3_shim"))) void rom3_14966(uint32_t slot)
{
    sis_foetick(slot, &rom3_foetick);
}

/* $1493C: walk the four Marble Munchers.
 *
 * Fourteen instructions and 40 bytes, and it takes NOTHING: $14940 is
 * `move.l #0x401302,D3`, so the base is the ROM's own immediate, and
 * the stride is `moveq 0x60,D0` four times against a byte counter.
 * One call site, no answer, no state. diff_1493c pins the whole of
 * it in five vectors - four calls at $401302 + k*$60, each returning
 * to $14956, and then an rts rather than a fifth.
 *
 * SO THE SHIM HAS NO ARGUMENTS EITHER, which is the point of taking
 * it with $14966: the entry's signature matches the ROM's exactly and
 * both of the port's arguments are supplied here. The base is spelled
 * as an offset into sis_cells because that is where the map says it
 * lives - 25 records of $56 end at exactly +$866 - rather than as the
 * bare $401302, which the map refuses as an overlapping cell.
 *
 * ITS CLOSURE IS $14966's, so everything that note says about the
 * wiring, the near-vacuous row and the arithmetic's witness applies
 * here one level up. No row of its own: what it owns is which four
 * addresses reach the callee, and diff_1493c already asserts that
 * against Atari on every one of them. */
__attribute__((section(".rom3_shim"))) void rom3_1493c(void)
{
    sis_foeall(SIS_ACTORREC_ADDR, &rom3_foetick);
}

/* $18E6C: queue a spawn record for a flavor and index.
 *
 * THIRTEEN CALL SITES, the most of any routine left, which is why
 * tools/candidates.py ranks it first - and the game enters it, from
 * frame 374. Both halves matter: that tool exists because a routine
 * with five call sites attract never enters gives a differential
 * nothing to compare.
 *
 * TWO LONG ARGUMENTS, EACH USED A BYTE AT A TIME. $18E74 and $18E78
 * read `(0xB,A6)` and `(0xF,A6)` - the low bytes of longs at +8 and
 * +$C, so the ROM pushes two longs and looks at one byte of each.
 * The pair is (type, index), the object handle described in
 * docs/record-format.md, and $18E88 writes the two bytes into
 * `(-$E,A6)`/`(-$D,A6)` before `pea`ing that address to $1B12A. The
 * port builds the same two bytes in its own stack local, which is
 * what the $1B12A call wants and what Atari does.
 *
 * NO CONTEXT, so this shim is a bare call. rom3_spawn carried
 * five addresses and so did board.c's and boardrespawn.c's shared
 * initializer: three are $18E6C's own operands and two were the
 * bounds it computes with `lea` off bases it already holds. */
__attribute__((section(".rom3_shim"))) void rom3_18e6c(int32_t a, int32_t b)
{
    sis_spawnrec((int)a, (int)b);
}

/* $286EE: draw a two-digit HUD count.
 *
 * Read the word, clamp the TOP only at $28704 and only as a SIGNED
 * compare, format it as two zero-padded decimals into the
 * descriptor's string, take the column from a ROM table, and blit.
 * Seven call sites, the most left once $18E6C landed.
 *
 * NO `link.w`, SO NO STACK LOCALS and none of $18E6C's trouble: the
 * prologue is `movem.l {A2 D3 D2}` and the arguments are read off SP
 * directly - `(0x10,SP)` the word address and `(0x17,SP)` the low
 * byte of the index long at `(0x14,SP)`. Nothing it hands onward
 * points into its own frame, so this row needs no `stackargs`.
 *
 * BOTH ADDRESSES ARE THE ROM'S OWN IMMEDIATES, read off the entry
 * rather than inferred: `movea.l #0x400434,A2` at $286FA is the blit
 * descriptor and `movea.l #0x23d3c,A0` at $28758 the column table.
 * The descriptor is a map cell now - the row has to name it to
 * witness it - and the column table is still a literal, as in
 * slots.h's header comment.
 *
 * THE BLIT WITNESS HAS TO BE WRITABLE. bios_stage_blit records the
 * request and then, on m68k, actually calls the BIOS. So `stage`
 * cannot live in ROM beside the rest of the context; it joins
 * rom3_paint_bank and rom3_foe_declined as a mutable static. */
static struct bios_blit rom3_blit;

static const struct sis_slotword rom3_slotword = {
    .desc = SIS_BLITDESC_ADDR,
    .xtab = 0x23D3Cu,
    .stage = &rom3_blit
};

__attribute__((section(".rom3_shim"))) void rom3_286ee(uint32_t wordaddr,
                                                       int32_t idx)
{
    sis_286ee(&rom3_slotword, wordaddr, (int8_t)idx);
}

/* $10392: clear every object array.
 *
 * Six loops, one per array, each writing +$18 of 0 and +$19 of the
 * loop counter. It is the best citation this port has for the object
 * system docs/record-format.md describes, and it settles two things
 * the rest of the evidence only suggested: that +$19 IS the index
 * within its own array, because this is what assigns it, and that
 * there are SIX arrays, the sixth being $400A9C on a $56 stride with
 * 25 records.
 *
 * NO ARGUMENTS AT ALL, and now that is true of the port too. The
 * ROM's entry takes none and every base is one of its own immediates,
 * so there was nothing for rom3_arms and board_arms to carry.
 *
 * THE FIELD NAMES WERE BORROWED AND MISLEADING, and this note said so
 * while keeping them: f0ba, f096, f07a, f006, effe and f016 are named
 * for the EXTENT TABLES in ROM, and they held the RECORD ARRAY bases
 * in work RAM that those tables point at. "Kept as they are so this
 * and board_arms stay one transcription rather than two spellings" was
 * the reason; one transcription of six wrong names is still six wrong
 * names, and slots.c names each array for the record type it holds.
 *
 * THE ORDER IS THE ROM'S, largest stride last, and the arrays are
 * contiguous: $400A9C plus 25 * $56 is exactly $401302. */

__attribute__((section(".rom3_shim"))) void rom3_10392(void)
{
    sis_armreset();
}

/* $25B40: seed a slot's windrose.
 *
 * Clear the selector at +$CA, then fill the x and y component
 * arrays at +$74 and +$84 from two ROM tables, eight words each,
 * and zero the z array at +$94. The rose starts FLAT and $1771E's
 * rotation - built by orient_tilt off the sine table - tilts it
 * into the plane of the surface the marble is on. So this is the
 * tile's tilt, held per slot as eight direction vectors.
 *
 * ONE LONG ARGUMENT, the record: `movem.l {D3 D2}` saves eight
 * bytes and $25B44 reads `(0xc,SP)`. Both tables are the ROM's own
 * immediates, `movea.l #0x1d3f4,A0` at $25B52 and $1D3FC at $25B66,
 * so there is no context to carry.
 *
 * IT SHIMS TO sis_windrose, WHICH IS THE POINT OF THE COMMIT. This
 * routine had been ported TWICE - sis_25b40 in slots.c and
 * sis_windrose in phys.c - and the slots.c copy had no caller but
 * its own host test. The duplicate is gone; respawn.c and slots.c
 * already call the survivor, and phys.c was already in ROM3. */
__attribute__((section(".rom3_shim"))) void rom3_25b40(uint32_t rec)
{
    sis_windrose((struct sis_player_rec *)(void *)ROM3_SLOT(rec),
                 (const int8_t *)ROM3_SLOT(0x1D3F4u),
                 (const int8_t *)ROM3_SLOT(0x1D3FCu));
}

/* $13068: the publish-request driver.
 *
 * Walks one drive record - the $56-stride kind at $400A9C, 25 of
 * them - and takes it down a mode dispatch: count a word down and
 * run the script when it reaches zero, bump one of two
 * counter/limit pairs, advance the request cursor, and run the
 * trailing request unless the record's flag holds 1. Flavor 3
 * first runs three countdown pairs that live in work RAM rather
 * than in the record.
 *
 * ONE LONG ARGUMENT, the record: `movem.l {A5 A4 A3 A2 D4 D3 D2}`
 * saves seven longs and $1306C reads `(0x20,SP)`.
 *
 * THE CLOSURE IS BOARD_DRIVE, which is the point of the commit
 * before this one. Its eight cells are $13068's own immediates and
 * the two tables beneath them are BOARD_PUBREQ and BOARD_SCRIPT -
 * the same initializers board.c and boardrespawn.c take, so ROM3
 * is the third USER rather than a third transcription. board.c's
 * note that they "are not transcribed yet" was stale for both. */
static const struct sis_13068 rom3_drive = BOARD_DRIVE;

__attribute__((section(".rom3_shim"))) void rom3_13068(uint32_t rec)
{
    sis_13068(rec, &rom3_drive);
}

/* $12FD0: the setup helper, and the one that drives all 25.
 *
 * Gate on the level word holding 2, sweep the player slots, plant a
 * record and copy $42 words into the redirect table, then run
 * $13068 over every drive record at $400A9C.
 *
 * NO ARGUMENTS AT ALL: `movem.l {D4 D3 D2}` and then straight to
 * `cmp.w (0x00400394).l` at $12FD6, with $400018 an immediate at
 * $12FE0. Everything it touches is one of its own literals.
 *
 * THE DRIVE POINTER IS WHY THIS WAITED. board.c carried `.drive =
 * NULL` and counted the declines, so the 25-entry loop did nothing
 * - a substituted $12FD0 would have skipped work Atari does, which
 * no row of its own would have shown. BOARD_DRIVE fixed that two
 * commits ago and this is the routine that needed it.
 *
 * `declined` still points somewhere real even though the branch
 * that counts is now unreachable: a null there would be a trap
 * waiting for anyone who sets .drive back. */
static struct sis_13068_decline rom3_drive_declined;

static const struct sis_12fd0 rom3_helper = {
    /* SIX CELLS AND `mem` GONE: the level word $12FD6 reads, the slot
     * base at $12FE0 and its count, the drive array base, and the two
     * flag bytes - $40075E and $40075C, the second of which was already
     * sis_reccount in the map. The routine reaches all six absolutely. */
    /* THE ROM'S OWN COPY, not sis_script_plant: this build substitutes
     * into the genuine cartridge, whose spawn tables still hold $1D854,
     * and sis_ptrmatch compares a record's script_src against those. */
    .plant = {(const uint16_t *)(const void *)SIS_AT(0x1D854u),
              SIS_DRIVETAB_ADDR},
    /* $11AC2's dbf runs its $41 immediate one past, so $42. */
    .copy = {0x40076Eu, 0x1D370u, 0x42u},
    .drive = &rom3_drive,
    .declined = &rom3_drive_declined
};

__attribute__((section(".rom3_shim"))) void rom3_12fd0(void)
{
    sis_12fd0(&rom3_helper);
}

/* $28624: upload the scores.
 *
 * Walk the player slots while a counter byte differs from the
 * count word, and for each slot whose request bit is set, format
 * the +$BC score long and blit it, then clear the request byte.
 *
 * NO ARGUMENTS: `movem.l {A2 D3 D2}` then `movea.l #0x400018,A2`
 * at $28628. Every address is one of its own literals, $40039C for
 * the request byte at $2863A among them.
 *
 * THE STRIDE IS THE PLAYER STRUCT'S OWN SIZE rather than a fourth
 * spelling of $E2: this walks TYPE 1, and records.h asserts
 * sizeof(struct sis_player_rec) against it, so a layout that
 * drifted from the stride would not build.
 *
 * IT SHARES rom3_blit WITH $286EE, which costs nothing: on a board
 * bios_stage_blit records the request and then actually calls the
 * BIOS, so the witness is only a witness and nothing in ROM3 reads
 * it back. Two routines recording into one is a conflated count
 * nobody consults.
 *
 * THREE ROM DETAILS THE PORT KEEPS, all in slots.h's header: the
 * counter is a byte compared sign-extended against a word, the
 * request byte is sign-extended before the mask so bit 7 reads as
 * every bit from 7 up, and the shift is an ASL.L by a byte count,
 * which gives zero at 32 rather than wrapping. */

__attribute__((section(".rom3_shim"))) void rom3_28624(void)
{
    sis_28624(&rom3_blit);
}

/* $1815A: the attract chaser.
 *
 * Walks a script of four-byte entries through the cursor at
 * $400446 - an x tile, a y tile, a speed and a sound index - and
 * steers the slot toward each in turn, asking for a sound when the
 * index is not negative and arming the timer at $40075A when the
 * script ends.
 *
 * THIS WAS BLOCKED UNTIL THE COMMIT BEFORE THIS ONE. Its sound
 * request was WITNESSED AND NOT PERFORMED - slots.h said so - so a
 * substituted $1815A would have run attract in silence. The $012A
 * service is called now, with the layout read off this routine's
 * own call site at $181FA.
 *
 * ONE LONG ARGUMENT, the slot. Every address is the ROM's own
 * immediate: $400446 at $18218, $40075A at $1820A and $242AA at
 * $181F0.
 *
 * `damp` IS NOT HERE because it no longer exists: sis_dampen takes
 * only a slot, and the pointer had been dead in this context since
 * that collapse. */
static struct sis_2b50_call rom3_sound;

static const struct sis_1815a rom3_chase = {
    .ptr = SIS_CHASECUR_ADDR,   /* $18218 */
    .timer = SIS_CHASETIMER_ADDR, /* $1820A */
    .sndtab = 0x242AAu, /* $181F0 */
    .snd = &rom3_sound
};

__attribute__((section(".rom3_shim"))) void rom3_1815a(uint32_t slot)
{
    sis_1815a((struct sis_player_rec *)(void *)ROM3_SLOT(slot), &rom3_chase);
}

/* $17F66: the marble driver.
 *
 * Takes one slot down one of four paths - dead, attract, steered or
 * falling - and dampens it on the way out. A +$18 of 2 or 3 returns
 * IMMEDIATELY, before even the dampener, so a dead slot does not so
 * much as fall: $17F6E and $17F78 are those two compares.
 *
 * THE ATTRACT WORD OUTRANKS EVERYTHING BELOW IT. When $400390 holds
 * 1 the chaser at $1815A drives the slot and this routine does
 * nothing else, which $17F84 tests and $17F8E acts on.
 *
 * ONE LONG ARGUMENT at (0x10,SP), past the three longs
 * `movem.l {A2 D3 D2}` saves.
 *
 * THE EFFORT PAIR IS ONE CELL, NOT TWO. $18008 and $18010 write a
 * slot's +$C6 to $4006AA and its +$C7 to $4006A8, which is exactly
 * what sis_effortpair describes - "+$C7 at +$0 and +$C6 at +$2" -
 * and the routine reaches it absolutely now rather than through two
 * context fields. The attract word went the same way: naming it
 * sis_master in the map is what let the last four fields go, leaving
 * a context that holds only sis_1815a's own.
 *
 * IT IS THE CALLER OF BOTH ROUTINES SUBSTITUTED BEFORE IT: $1815A
 * at $17F8E and $26196 at $180B0, so both lose their entries to
 * this and are watched at their own symbols. */
static const struct sis_17f66 rom3_marbdrive = {
    .attract = &rom3_chase
};

__attribute__((section(".rom3_shim"))) void rom3_17f66(uint32_t slot)
{
    sis_17f66((struct sis_player_rec *)(void *)ROM3_SLOT(slot), &rom3_marbdrive);
}

/* $283C2: initialise the pen table.
 *
 * Two loops. The first blanks six words on each of THIRTY rows -
 * the first three and the last three, $4E apart - by asking the
 * BIOS at $224 for each row's address and writing $3400. The
 * second paints a run of characters at positions taken from three
 * live ROM tables, through the BIOS at $218.
 *
 * NO ARGUMENTS: `movem.l {A3 A2 D4 D3 D2}` and then straight to
 * `clr.b D2b`. Every address is its own literal.
 *
 * THE COLUMN TABLE DEPENDS ON THE PLAYER COUNT, which is the only
 * branch in it: $28412 compares $400396 against 1, taking $23C2C
 * and TWELVE entries for one player or $23CA4 and TWENTY-FOUR for
 * two. The host fixture's PN_C1 and PN_C2 are sized 12 and 24,
 * which is the same fact reached from the other side.
 *
 * THE VIDEO CELLS WERE NEVER ESTABLISHED IN THE PORT - no
 * production struct bios_video existed, only test fixtures - so
 * they are read off $37E4, the routine bios_vaddr models:
 * `move.l #0xa03000,D3` is the window, `tst.w (0x00401f42).l` the
 * mode. The shift table is $72A5 and NOT $72A4, because the ROM
 * indexes it as `(0x1,A0,D1)` with A0 at $72A4 - bios.c's own
 * comment records that off-by-one. */

__attribute__((section(".rom3_shim"))) void rom3_283c2(void)
{
    sis_283c2();
}

/* $15A12: plant the steel marbles this level calls for, then sweep
 * away the one the marble has walked away from.
 *
 * TWO BYTE ARGUMENTS, a class pair derived by the caller from the
 * scroll position: `move.b $1B(A7),D2` and `move.b $1F(A7),D3`, so
 * D2 is c1 and D3 is c2. c1 takes the range test against the entry's
 * two span bytes and c2 the equality test, which is the straddle -
 * the marble has just crossed the boundary the entry names.
 *
 * THE LEVEL LIST IS AT $22706, indexed by `$400394 * 4`, and it is
 * one of FIVE such tables; docs/record-format.md has them all.
 * Level 1's list is empty, which is why this array read dead for so
 * long. $1EFFE is type 2's two-long pointer table, which the free
 * scan walks rather than striding the records itself.
 *
 * $400696 AND $400698 ARE NOT MAP CELLS. $15ADA and $15AE0 write
 * $FFFF to both on every plant, which reads as invalidating a
 * cached pair rather than storing anything, and nothing else in the
 * port names them yet.
 *
 * THE KILL SWEEP TAKES NO WIRING AT ALL NOW. This used to pass
 * &sis_board_respawn.kill rather than stand up a tenth context for
 * nine fields; sis_killslot reaches the player base and the count
 * word itself, so there is nothing to pass.
 *
 * THE CLASS PAIR IS AN ARGUMENT AND NO LONGER A CONTEXT FIELD. It
 * had to be: a per-call copy of the template compiles to a memcpy
 * this link has no room for, and a mutable template lands in .data,
 * which rom3.ld refuses outright. Making it a parameter also fixed
 * a real bug - dchain.c computed the pair and never stored it, so
 * sis_steelieplace ran on whatever the wiring held, invisible because
 * board_rsp.c DECLINES the whole $144E4 that reaches here. */
static const struct sis_steelieplace rom3_steelieplace = {
    0x22706u,            /* $15A26, the per-level spawn lists */
    SIS_LEVEL_ADDR,      /* $15A1E */
    /* $1EFFE WAS HERE, type 2's two-long pointer table, and it was the
     * very immediate $1599A loads for itself. sis_steeliefree reads it
     * through sis_extab_t2 now and takes no argument, which is the
     * ROM's own arity. */
    SIS_MARBREC_ADDR,    /* $4009A4, the two records */
    /* $15ADA AND $15AE0 WERE HERE as $400698 and $400696, which is
     * what the ROM writes - this shim had them right and the host
     * fixture pointed the same two fields at its own base. The field
     * pair is gone and sis_steelieplace writes the literals. */
    &sis_board_respawn
};

__attribute__((section(".rom3_shim"))) void rom3_15a12(int p1, int p2)
{
    sis_steelieplace(p1, p2, &rom3_steelieplace);
}

/* $14C46: plant the Marble Munchers this level calls for, then sweep
 * away the one the marble has left behind.
 *
 * THE SAME ROUTINE AS $15A12 WITH DIFFERENT CONSTANTS, which is the
 * point: same `$400394 * 4` index, same $FF-terminated list of
 * 8-byte entries, same `def[0]`/`def[1] << $13` plus $40000 into the
 * head's pos_x and pos_y, same five slots on a node's stride 6. Only
 * the table, the array and a handful of fields differ. The span
 * lands at +$52 rather than +$76 and the graph at +$4A rather than
 * +$6E, and records.h had already called those way_head and way_cur
 * before this routine was read.
 *
 * MODE 0 ON EVERY PLANT - $14D1E clears it where $15B12 writes $20.
 * No type 4 record is ever BORN in mode 1, which is what casts doubt
 * on docs/record-format.md calling mode 1 the enemy marble; i19p.
 *
 * $1F006 IS TYPE 4'S FOUR-LONG POINTER TABLE, read at $14BDC, which
 * the free scan walks instead of striding the records. $401302 is
 * the array itself, which $14940 holds as an immediate and memmap
 * already describes as the four Marble Munchers.
 *
 * THE UNQUEUE PAIR IS NOT NEW WIRING. $4003BC and $1F0E2 are what
 * boardrespawn.c already proved at $18F52 and $18F70; they are
 * spelled as literals here only because a static initialiser cannot
 * read another object's members. */
static const struct sis_foeplace rom3_foeplace = {
    0x2257Au,            /* $14C5A, the per-level spawn lists */
    SIS_LEVEL_ADDR,      /* $14C52 */
    0x1F006u,            /* $14BDC, type 4's four-long table */
    0x401302u,           /* $14940, the four records */
    0x20C18u,            /* $14D42, the sequence both cursors get */
    &sis_board_respawn,
    &rom3_foepack,
    0x4003BCu,           /* $18F52, as boardrespawn.c has it */
    0x1F0E2u             /* $18F70 */
};

__attribute__((section(".rom3_shim"))) void rom3_14c46(int p1, int p2)
{
    sis_foeplace(p1, p2, &rom3_foeplace);
}

/* rom3_acidpack IS GONE. It held the three cells $1778E uses - the
 * display pair and the height word - and board.c's own closure held the
 * same three under the B_G690/B_G692/B_H97E spelling, which is the tell
 * that they were facts rather than a caller's choice. sis_1778e reaches
 * them absolutely now and takes only the record. */

/* $17346: plant the acid pools this level calls for, then sweep away
 * the one the marble has left behind.
 *
 * THE ODD ONE OF THE FIVE SPAWNERS, twice over.
 *
 * ONE ENTRY PLANTS A WAVE. $173A4 reads the entry's attr: $05 sets
 * the loop bound to 1, anything else to 6, and the body allocates a
 * record per iteration. Level 3's list is one $05 entry and six
 * others, so the first two fill all seven records and the rest are
 * LATER waves, spawning as earlier pools die. $172C2 returning -1
 * is what cuts a wave short.
 *
 * LEVEL 3'S POSITIONS ARE RANDOM. When the entry's def is zero the
 * code picks a window into the pointer array at $23D62 by a
 * $13A98(2) coin flip - the bounded random helper on the LFSR at
 * $4003A6 that docs/decomp-inventory.md already documents. Level
 * 6's entries name their own def and are fixed.
 *
 * NO A/B ROW IS POSSIBLE. Acid pools exist on LEVELS 3 AND 6 ONLY
 * and attract runs 1 and 2, so this walks an empty list and returns
 * every time the harness could watch it. Measured, not assumed:
 * watching the first four type $0E status bytes across 2800 attract
 * frames gives ZERO byte writes. The coverage is diff_17346.rhai,
 * which pokes the level word, the seed and the records and drives
 * the plant for real, plus play-testing - $14966 and $1493C are the
 * precedent for a substitution carried by its differential.
 *
 * $4003A6 HAS NO MAP CELL and is a literal here; the four windows
 * and the list are ROM addresses. The unqueue pair is
 * boardrespawn.c's, as $14C46's is. */
static const struct sis_17346 rom3_acid = {
    0x401482u,           /* $172D8, the seven records */
    0x23D4Au,            /* $1735A, the per-level spawn lists */
    SIS_LEVEL_ADDR,      /* $17352 */
    0x4003A6u,           /* the LFSR seed the coin flip steps */
    0x23D62u,            /* attr $05, coin 0 */
    0x23D66u,            /* attr $05, coin 1 */
    0x23D6Au,            /* otherwise, coin 0 */
    0x23D82u,            /* otherwise, coin 1 */
    &sis_board_respawn,
    /* `.move` STOOD HERE with ROM3_MEM, a slot template, and the player
     * base and count - the four fields of struct sis_acidmove. All four
     * were the callees' own, so the field and the struct are gone. */
    0x4003BCu,           /* $18F52, as boardrespawn.c has it */
    0x1F0E2u             /* $18F70 */
};

__attribute__((section(".rom3_shim"))) void rom3_17346(int p1, int p2)
{
    sis_17346(p1, p2, &rom3_acid);
}

/* $12DFA: arm the scripts this level calls for, then unplant the
 * ones the marble has left behind.
 *
 * THE FIFTH SPAWNER, and the one that plants BEHAVIOUR rather than
 * a creature. The records at $400A9C are sis_drive_rec - script,
 * script_src, cursor, countdown, flavor - which $12FD0 ticks every
 * frame and $12896 runs, so what an entry hands over is a SCRIPT.
 * Crossing a boundary as the marble descends arms a scripted event.
 *
 * SIX-BYTE ENTRIES, the only spawner's that are: two span bytes and
 * a pointer, with no attr byte to carry.
 *
 * A NULL POINTER TAKES A RANDOM ARM, and a different one from the
 * acid pools': sis_rand picks one of FOUR sixteen-byte sub-tables
 * at $1DED8 and the loop plants all four of that table's longs, so
 * one entry arms four scripts at once. The acid spawner picks a
 * window and plants one or six.
 *
 * IT DELEGATES. Where the other four write record fields
 * themselves, this one writes only the span at +$52/+$54 and calls
 * sis_recctl - sub-op 0 to plant, sub-op 1 in the sweep to unplant.
 * sis_recctl reads its own four cells out of the map, which is what
 * collapsed its shim, so none of them appear here.
 *
 * EVERY LEVEL HAS ENTRIES, level 1 included with thirteen, so this
 * one needs no unusual warmup - unlike $17346, whose pools exist
 * only on levels 3 and 6. */

/* THE ROM'S OWN TABLES, CAST IN PLACE AND NOT DECODED. $1DEC0 holds six
 * longs, which is what a compiler emits for an array of six pointers to
 * spawn lists, and $1DED8 holds four rows of four the same way. On the
 * cartridge a pointer IS those four big-endian bytes, so naming them as
 * the arrays they are costs nothing and reads nothing: no at_u32, no
 * `level * 4`.
 *
 * THIS BUILD MUST USE THESE, not the generated sis_script_levels. The
 * genuine cartridge's own spawn lists are what every unsubstituted
 * reader still sees, and sis_ptrmatch compares a record's script_src
 * against the pointers in them, so planting ours would make the matcher
 * miss and plant a second record. A full cartridge wires the generated
 * tables instead; see board.c. */
#define ROM3_LVLTAB                                                     \
    ((const struct sis_script_entry *const *)(const void *)SIS_AT(0x1DEC0u))
#define ROM3_SUBTAB                                                     \
    ((const uint16_t *const (*)[SIS_SCRIPT_SUBTAB_LEN])(const void *)   \
         SIS_AT(0x1DED8u))

__attribute__((section(".rom3_shim"))) void rom3_12dfa(int p1, int p2)
{
    sis_transplant_from(p1, p2, ROM3_LVLTAB, ROM3_SUBTAB);
}

/* $1BBAA: the slot-loop guard leaf.
 *
 * NOT A SPAWNER, despite sharing the shape. It was found by the same
 * `$400394 * 4` search and it indexes two per-level tables the same
 * way, but it ALLOCATES NOTHING. When the armed flag is set and the
 * level's threshold byte beats the compare byte, it walks the player
 * slots for a live mode-0 one whose window word is 2 < w < 7 and
 * whose spawn_attr appears in that level's class list; one match
 * disarms the flag and stamps +$CB on every live slot.
 *
 * ZERO ARGUMENTS: $1BBAA is `movem.l D2-D3/A2` and then straight to
 * the level word, with no class pair taken off the stack. It is the
 * one routine of the five that takes none.
 *
 * IT ARMS AT FRAME 378 AND NEVER FIRES IN ATTRACT, measured:
 * $40076C goes to 1 at $10FAC and is still 1 at frame 2800, so the
 * flag check passes from 378 on and the deeper gate always refuses.
 * A row can witness the gate, not the firing arm.
 *
 * EVERY ADDRESS IS board_rsp.c's board_arm, which harvested four of
 * them off a live board and read the other three out of the
 * listing. Spelled again here rather than shared because that
 * object is the board image's. */

__attribute__((section(".rom3_shim"))) void rom3_1bbaa(void)
{
    sis_1bbaa();
}

/* $1B5C2: fold a slot's velocity through the support flags and ask
 * for the bounce sound when anything changed.
 *
 * ONE ARGUMENT, the slot: $1B5C6 is `movea.l $24(A7),A2` behind a
 * `movem.l D2-D6/A2-A4`, which is eight longs, so the displacement
 * is the saved registers plus the return address and nothing else.
 * The port already took the slot first, so nothing had to move.
 *
 * $40066A IS THE DISPLAY BLOCK and the routine reaches the support
 * flags, sub-tiles, heights and position snapshots as displacements
 * off it - $1B5CA loads it into A3 and keeps it there. The two
 * velocity-changed flags are $400666 and $400668, and the sound pair
 * is the one board_rsp.c already proved at $158AC.
 *
 * NO CONTEXT, so this is a bare jmp: all five cells were facts about
 * the board and src/slots.c names them itself now, which took the
 * wrapper from 77 cycles to 12. The note about which pair of flags is
 * the right one moved there with them, since that is where a future
 * reader will be standing. */
__attribute__((section(".rom3_shim"))) void rom3_1b5c2(uint32_t slot)
{
    sis_bounce((struct sis_rec_head *)(void *)ROM3_SLOT(slot));
}

/* $160F6's four wired cells. The extent table it indexes is $401C28,
 * which $16112 loads into A1 and then takes +$8, +$10 and +$18 off for
 * the three sibling scans; the display block is the usual $40066A,
 * named here by the pair $16106 and $1610C load as A4 and A3 - the
 * block's sub_x and sub_y at $40069E and $4006A0. The sound pair is
 * $158AC's, as everywhere else. */
__attribute__((section(".rom3_shim"))) void rom3_160f6(uint32_t slot,
                                                       int32_t ground)
{
    sis_support((struct sis_player_rec *)(void *)ROM3_SLOT(slot), ground);
}

/* $189E2: walk the HUD records and pack each one's screen position.
 *
 * NOTHING TO SHIM, which is the cleanest a shim gets. $189E2 takes no
 * arguments - its prologue is `movem.l {D3 D2}` and then straight to
 * work - and all three addresses it uses are instruction immediates
 * that the map already names: `tst.w (0x00400394).l` at $189E6 is the
 * level word, `move.l #0x40098c,D3` at $189F0 is sis_hudrec, and
 * `cmp.w (0x00400396).l,D0w` at $18A10 is the slot count. So this is a
 * bare jmp and the port takes void.
 *
 * ITS LEAF WAS SUBSTITUTED FIRST, which is why this one is cheap:
 * $18A1E went in with the sis_hud_rec record, so the walk had nothing
 * left to establish but its own three cells and the $0C stride, which
 * is that record's sizeof.
 *
 * THE GATE IS INVERTED from $1912C's, which reads the same $400394
 * word: this runs only while that word is ZERO, so it is live in
 * attract and dead in a round. */
__attribute__((section(".rom3_shim"))) void rom3_189e2(void)
{
    sis_189e2();
}

/* $1725A: one acid pool's tick - bump the counter, and on reaching the
 * limit advance the animation cursor, rewinding and stepping the
 * position when it hits the terminator.
 *
 * THE DENSEST ROUTINE IN THE CANDIDATE SET, 119 entries in attract,
 * which is why it was taken first: a row and an oracle both get real
 * material from it.
 *
 * ITS RECORD IS NAMED IN FULL NOW, and naming it is most of what this
 * substitution was. Four cells had no name: +$24 and +$25 turn out to
 * be the ACTOR record's counter and limit at the same two offsets, and
 * +$3A and +$3E are the animation cursor and head that
 * docs/record-format.md's divergence table had already placed for type
 * $0E - documented for months with nothing in records.h naming them.
 * They are NOT the +$2C/+$30 pair beside them: those move the pool
 * along its graph, these animate it in place.
 *
 * AND THE CONTEXT IS GONE. It read "THE CONTEXT IS `move` AND NOTHING
 * ELSE, and that one is honest: sis_acidmove still carries a base of
 * its own, so this routine forwards rather than reaching, and `move` is
 * a template whose `.slot` this fills per call, which is why it cannot
 * be a constant." Every part of that was true and none of it is now:
 * sis_acidmove takes a record, so there is no template to fill, no
 * pointer to push, and no wrapper - slots.h's own note put the cost of
 * that wrapper at 77 cycles on a routine the ROM does in 69. */
__attribute__((section(".rom3_shim"))) void rom3_1725a(uint32_t rec)
{
    sis_1725a((struct sis_acid_rec *)(void *)ROM3_SLOT(rec));
}

/* THE WALK OVER THEM, and it takes nothing: $17234 states the array's
 * base as an immediate and sis_acidall reaches it, so the shim is the
 * context pointer and nothing else. Shares rom3_acidtick with the leaf
 * above - the two are the same walk - which is why this sits here
 * rather than with its own closure. */
__attribute__((section(".rom3_shim"))) void rom3_17230(void)
{
    sis_acidall();
}

/* THE LEVEL 5 RECORD WALK, over the nine type 7/8/9 records records.h
 * now names. One field survives in its context and it is not ours to
 * drop: sis_facing is its own port and still carries a base, an RNG
 * cell and three tables. Everything that was $1912C's own - the level
 * word, the player array and its count, the record base, and
 * sis_199d6's three publish cells - is reached absolutely.
 *
 * ITS GATE IS A LEVEL TEST, which is what makes this routine unusual to
 * verify: $400394 must hold 4, so it runs on LEVEL 5 and nowhere else.
 * attract never enters it and neither does the diag menu, so ab_sub and
 * ab_cycles - which drive from one or the other - cannot reach it at
 * all. There is no row for it in routines.rhai and there cannot be one.
 * oracle_effects covers it instead, from the all-levels recording,
 * because a planted call does not need the ROM to make the call.
 *
 * SO THIS ONE SHIPPED UNMEASURED, and that is a gap rather than a
 * decision: the standing rule is to measure a substitution and then try
 * -O2, and no instrument here can time a level-5 routine. -Os stands
 * because nothing established an alternative. Filed as
 * project-sisyphus-bb80, which proposes teaching ab_cycles the same
 * `movie` field oracle_effects now takes. */
/* `rom3_recfoe` AND `rom3_recwalk` ARE GONE, and what they held is the
 * best evidence that struct sis_foe was never this family's. The eight
 * fields were spelled out here as literals - $4003A6, SIS_SLOTS_ADDR,
 * SIS_NSLOTS_ADDR, SIS_DRIVEREC_ADDR + $DF4, $24496, $244B6 and $244D6 -
 * and every one has since been shown to be a CALLEE's own operand or a
 * cell that was already named:
 *
 *   $4003A6              the rand routine's absolute at $13AA2, and it
 *                        has a map cell now, sis_rng
 *   SIS_SLOTS_ADDR       already named; sis_seek reads it directly
 *   SIS_NSLOTS_ADDR      likewise, the count word
 *   SIS_DRIVEREC_ADDR+$DF4  $193E8's immediate, the nine t789 records
 *   $24496               $1949C's, now sis_solidmap
 *   $244B6, $244D6       $19984's and $1999C's, now sis_stepx/stepy
 *
 * So the wiring was right about the ADDRESSES all along and wrong only
 * about whose they were. */
__attribute__((section(".rom3_shim"))) void rom3_1912c(void)
{
    sis_1912c();
}

/* $28232, THE FRACTION BANNER. All eight of its addresses are ROM
 * immediates in the routine itself, so the context is the blit witness
 * and nothing else - the same `stage` every blitting shim here carries.
 *
 * Called constantly in attract: 313 calls by frame 1001 and thousands
 * across the demo, which is why this one gets an ordinary row where the
 * last two needed a recorded game. */
/* THE TYPE $0F PAIR, both on the record records.h now names and both
 * reachable only from a recorded game: $19BAA's gate wants the level
 * word at 4, so its body runs on LEVEL 5 alone. A call census ran
 * BEFORE the port rather than after - 0 calls to $19E42 in the whole of
 * attract against 6398 under the recording - which is the check the
 * last two routines earned the hard way.
 *
 * rom3_foepub serves the $1BB08 publish and sis_board_respawn the
 * ground query, both already here for the foe chain. */
/* THE MARBLE PAIR, $158F6 and $158CC, both substituted below.
 *
 * THE DECLINE IS A REAL GAP AND THE CENSUS THAT SAID OTHERWISE COULD
 * NOT HAVE SEEN IT. The paragraph here read "a census says the decline
 * costs nothing on this path: $121B8 is entered 113 times by frame 662
 * and NOT ONCE from the marble walk". At frame 662 BOTH marble records
 * are status 0, and $158FC's `tst.b (0x18,A2)` returns on that before
 * the walk reaches anything, so that window could not observe the call
 * it reported absent.
 *
 * MEASURED INSTEAD, in plain attract with watches on both status bytes:
 * record 1 is live from frame 2032 to 2651 and again from 5127, record
 * 0 from 2619 to 3469 and again from 5714, and around 2619 to 2651 BOTH
 * are live. A breakpoint on $01598C, the `jsr $121B8` inside $158F6,
 * stops in frame 2621 with A2 at $4009A4. So the ROM DOES call $121B8
 * from the marble walk, and `board_158cc.shell` is NULL.
 *
 * THE SHIMS GO IN ANYWAY, because the gate is what settles the cost:
 * check-sub pairs the calls and check-effects compares every write
 * below the stack floor, and either one reaching the fall-through path
 * with a declined shell will say so. A prediction that it diverges is
 * worth less than the row, and the row is cheap. If it passes, the
 * reason must be read off the row rather than assumed.
 *
 * THE LINK WAS A BLOCKER TOO AND THAT BLOCKER IS GONE. A shim for $158CC
 * used to fail with `undefined reference to sis_shell_step` - it was
 * then its own TU outside ROM3_SRCS, and --gc-sections only dropped the
 * reference while nothing reached sis_158f6. Adding it linked that and
 * dragged sis_proxwalk, sis_pairswap, sis_planehit and sis_ranim live,
 * whose struct copies lowered to memcpy, which a freestanding link has
 * no libc for.
 *
 * ALL FOUR OF THOSE COPIES WERE `struct sis_kill k = r->kill` tweaking
 * two ints, and `clear` and `grant` left that struct to become
 * arguments - the struct itself is gone now, its last two fields being
 * $15BD0's own player base and count word, so there is nothing left to
 * copy. collide.o, t6g.o and respawn.o now carry no libc relocation
 * at all, and ROM3 links with `-u sis_shell_step` forcing the whole subtree
 * live: 50,482 bytes of 128K against 37,844 without it, so the closure
 * costs 12,638 bytes and the cartridge has the room.
 *
 * SO THE COST WAS NEVER CONTEXT and is no longer closure either. The
 * pair is ready to substitute; it is unstarted work, not withheld. */

/* BOTH SHIMS WERE WITHHELD, and this is the THIRD first-board-run in a
 * row to diverge - after $28232 and $1844A. $19E42's row reported 33 of
 * 60 probes differing, 20 bytes each, and the shape says the two sides
 * take DIFFERENT ARMS rather than computing a different value: on the
 * probes that differ the ROM writes $40074E..$400751 and
 * $400988..$40098B and touches the record not at all, which is the
 * sight-scan path, while ours writes three runs inside the record at
 * +$28, +$2E and +$34 that the ROM does not.
 *
 * THAT WAS DIAGNOSED AS struct sis_sstate AND THE DIAGNOSIS IS SPENT.
 * The paragraph here used to say the cause was a port invention
 * holding $40074E and $400988 in a local, and that the fix was to
 * "move sis_sstate onto those two cells, which changes sis_sight's
 * contract for every caller, so it is its own change". BOTH HALVES ARE
 * DONE AND NEITHER CLOSED THE ROW:
 *
 *   - sis_sight has written both cells since the three fixes
 *     oracle_effects.rhai lists, which took the row from 20 differing
 *     bytes to 1. Those were the cells belonging in RAM at all, the
 *     parity being a LONG, and the flip's position.
 *   - struct sis_sstate itself is GONE now, and it cost nothing to
 *     remove: `cur` was never read by anything and no caller needs to
 *     carry the parity, because both sides recompute `(l6 ^ r) & 1`
 *     per row before any use. A carried cell and a fresh local are
 *     indistinguishable to the game.
 *
 * SO THE REMAINING BYTE IS NOT A STATE PROBLEM. It is $40098B's final
 * resting value, ours 1 against the ROM's 0, because our inner loop
 * reaches the parity path three times where the ROM reaches it six.
 * The guard is instruction-exact - $26960..$26972 is
 * `h >= local_c - $10` on sign-extended WORD operands and src/phys.c
 * compares the same two the same way - so the divergence is upstream
 * in `h`, which is sis_height's answer minus s19. ANYONE PICKING THIS
 * UP SHOULD START IN sis_height, not here. project-sisyphus-zuc7
 * carries it, and oracle_effects.rhai carries the write counts.
 *
 * NOT THE ARM TEST AND NOT THE RECORD TYPING, both of which were
 * checked against $19EAC..$19ED2 and the CT_ASSERTs.
 *
 * The closures go with the shims, because an unreferenced static const
 * is -Werror here; records.h and dchain.c keep the typing, which
 * `make check` and diff_19e42's vectors do cover. */

static struct bios_blit rom3_banner_blit;

static const struct sis_28232 rom3_banner = {
    &rom3_banner_blit
};

__attribute__((section(".rom3_shim"))) void rom3_28232(void)
{
    sis_28232(&rom3_banner);
}

/* THE SHIM WAS WITHHELD ONCE AND IS BACK, which took finding a real port
 * bug. Substituting it first turned $28624's row red on 55 of 60 calls -
 * a written region reading $211C under Atari and $302 under ours - and
 * $28232's own row agreed on all 60, so the routine's own witness could
 * not see it and the neighbour's three declared cells could not say
 * what wrote it.
 *
 * THE EFFECTS ORACLE NAMED IT IN ONE RUN, because it compares every
 * write rather than a declared few: the ROM wrote six bytes we did not
 * - $40041C, $400422 and $4006D0 - and $40041C is sis_28e3c's own
 * (0x21, 0x1C) arguments landing in a descriptor the port never
 * touched. TWO DESCRIPTORS, one per text call; src/slots.c has the
 * detail. Fixed, and 40 probes now agree on every write.
 *
 * 18503 ROM cycles against our 8931, 0.48x.
 *
 * SHARING rom3_blit FOR THE WITNESS WAS TRIED AND IS WRONG, noted so it
 * is not repeated: bios_stage_blit advances the witness's own counter
 * and $28624's row reads it, so two shims on one witness is a bug of
 * its own. A witness is per-routine state, not a scratch buffer. */

/* $1844A, THE LEVEL 4 WAVE DRIVER, over the 36 row records records.h
 * names. Its gate is the level word holding 3 plus the arm byte at
 * $400760, so it runs on level 4 only - attract never enters it and
 * ab_sub cannot pair it. oracle_effects covers it from the recording.
 *
 * NO `mem`: the gate, the arm byte and the record base are reached
 * absolutely, and so is everything sis_unqueue touches - the base was
 * being forwarded to it and nothing else. */
static const struct sis_1844a rom3_wave = {
    /* THE DELIVERING PATH. The ROM's wave driver jsr's $158AC and that
     * ends in BIOS $23C; without this the substituted driver would be
     * silent on level 4. It is NOT what fixed this routine's probes -
     * those were the vblank handler's writes - and that was checked
     * rather than assumed. */
    rom3_158ac,
    0x242F6u,            /* the id table for ids under $18 */
    0x400764u,           /* the pointer cell naming the table for $18+ */
    0x21342u,            /* the sequence head a fired record is given */
    0x1EFB6u, 0x1EFD6u,  /* the near and far sound tables */
    0x4003B8u, SIS_SND_LATCH_ADDR,
    SIS_DLIST_ADDR, SIS_IDMAP_ADDR,
    /* An integer-to-pointer cast, as board.c's is and for the same
     * reason: going through a byte base would trip -Wcast-align. */
    (uint16_t *)0x4003A6u,
};

__attribute__((section(".rom3_shim"))) void rom3_1844a(void)
{
    sis_1844a(&rom3_wave);
}

/* THE MARBLE PAIR. No context is built here: board_158cc is one object
 * in board.c and both images point at it.
 *
 * ONE ARGUMENT AND NONE, read off the ROM. $158F8 is
 * `movea.l (0x8,SP),A2` after one pushed long, so the dispatcher takes
 * the record and nothing else; $158CC takes nothing, holding the base
 * as `move.l #$004009A4,D3` and the count as `cmpi.b #0x2,D2b`.
 *
 * THE FLAG IS 1 BECAUSE IT IS A RESIDUE. The ROM pushes only the slot,
 * so $1B9CC reads the leftover stack word, which on this path is the
 * pointer $158CC pushed: $4009A4 or $400A20, low byte $A4 or $20, both
 * nonzero. machine.c already passes 1 for that reason.
 *
 * THE SHELL IS WIRED, AND IT HAD TO BE. With `.shell` declined these
 * two linked and ran and were WRONG: the effects oracle reported 92
 * bytes the ROM writes and we did not, every one `our=-` rather than a
 * different value - the whole of $400666 to $4006A7, then
 * $40074E..$400751, $400988..$40098B and the live record's deep
 * fields, which is $121B8's output. See board.c for the context and
 * oracle_effects.rhai for the rows that caught it. */
__attribute__((section(".rom3_shim"))) void rom3_158f6(uint32_t slot)
{
    sis_158f6((struct sis_marble_rec *)(void *)ROM3_SLOT(slot), 1,
              &board_158cc);
}

__attribute__((section(".rom3_shim"))) void rom3_158cc(void)
{
    sis_158cc(1, &board_158cc);
}


/* $15D10: pick the nearest entry in a marble's target table and store
 * its address in the record.
 *
 * NO CONTEXT AT ALL, which makes it the cheapest shim since $121A6 -
 * one stack argument and everything else reached through the record.
 * The ROM takes it the same way: `movem.l d2-d6` saves 20 bytes and
 * $15D14 reads the pointer from $18(A7), so the single long is the
 * record.
 *
 * THE TABLE IS NOT A CONTEXT CELL EITHER. It is def_base, a pointer
 * living in the record, so dropping `mem` cost nothing - the walk was
 * already indirect and only the base it was added to was a fiction.
 *
 * A MARBLE RECORD BY THE ARRAY, not by the offsets it touches: both
 * ROM callers sit under $158F6, whose argument is a marble record, and
 * marble_rec already asserted def_cur at +$6E and def_base at +$72.
 *
 * NOTHING ENTERS THIS SHIM ANY MORE, AND IT STAYS ANYWAY. Substituting
 * $158F6 took both of those callers into ROM3, where sis_retarget and
 * sis_mover's sis_match reach sis_nearest as ordinary C calls; $30428
 * goes unentered across 3000 frames of attract while sis_nearest fires
 * at 2282. That is the dead-shim shape, and the usual answer is to
 * collapse it.
 *
 * NOT HERE: this symbol is how the effects oracle PLANTS a call. Its
 * $15D10 row resolves the shim before anything else and throws without
 * one, so removing these four lines would delete a board check that
 * plants both calls from one snapshot and therefore cannot drift -
 * which routines.rhai names as one of this routine's two remaining
 * instruments, the ab row having been retired under drift. The entry
 * patch it costs is six bytes.
 *
 * It would also hand the two ROM call sites back to Atari's $15D10.
 * They are unreached today, so that changes nothing now and silently
 * changes what runs there the day something reaches them. */
__attribute__((section(".rom3_shim"))) void rom3_15d10(uint32_t rec)
{
    sis_nearest((struct sis_marble_rec *)(void *)ROM3_SLOT(rec));
}

/* $1953E: pick an enemy's facing animation from its kind and the sign
 * of its two velocities.
 *
 * THE FIRST MOVIE-ONLY SUBSTITUTION. Attract never enters it - the
 * demo plays level 1 and these enemies are not there - and the only
 * reason it is here is that tools/candidates.py now censuses the
 * six-level recording too. Under the movie it fires from frame 9183.
 *
 * WHICH CHANGES THE INSTRUMENTS, and that is the whole shape of this
 * one. ab_sub needs two builds stepping the same frames and a played
 * game drifts them apart, so there is no routines.rhai row; ab_cycles
 * needs the same pairing and is out for the same reason, which is the
 * lesson $1912C and $1844A paid for. What is left is the effect oracle,
 * which plants both calls from ONE snapshot, and check-cycles-planted
 * for the number. Both are movie-driven already.
 *
 * ONE ARGUMENT, NO CONTEXT, and the record is typed: $19540 takes the
 * pointer from $8(A7) and every cell is inside it - a word at +$0 and
 * one at +$4 for the velocity signs, the kind byte at +$25, and
 * seq_cur at +$1C for the answer. */
__attribute__((section(".rom3_shim"))) void rom3_1953e(uint32_t rec)
{
    sis_seqpick((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

/* $285B0: grant an award - accumulate the indexed delta, copy the
 * indexed long into the player's `award`, and park three flags.
 *
 * EIGHT CALL SITES, the most of anything substituted so far, and the
 * shim is two arguments because THAT IS WHAT THE ROM TAKES. The port
 * had six: a `mem` base, three addresses and the index. $15C1A settles
 * it - `pea $0003`, the slot, and nothing else - and $285C2/$285DE then
 * load the two tables as immediates. The third address, `accflag`, was
 * not even this routine's: $285D2 pushes only the delta and the slot,
 * so the flag is sis_accum's and sis_accum already names it.
 *
 * SO FOUR OF SIX ARGUMENTS WERE FICTION, carried through four separate
 * wiring contexts. tools/memmap.py names the tables now, which is what
 * let them go: sis_awarddelta and sis_awardlong, bounded by each other
 * and by an index that reaches 15.
 *
 * THE RECORD WAS ALREADY KNOWN - the body cast its `uint8_t *slot` to
 * struct sis_player_rec * on the first line - so the bare-slot rule
 * cost nothing here but the signature, and the three parked flags got
 * names for the first time: flag68, flag69 and flag_d8.
 *
 * +$70 IS INSIDE def_cur and is written as def_cur[2] rather than
 * given a field of its own; see the note at the write. */
__attribute__((section(".rom3_shim"))) void rom3_285b0(uint32_t slot,
                                                       int32_t idx)
{
    sis_award((struct sis_player_rec *)(void *)ROM3_SLOT(slot), (unsigned int)idx);
}

/* $18F46: find a (bank, id) entry in the display queue, clear it, and
 * close the gap behind it.
 *
 * TEN CALL SITES AND NOT ONE ATTRACT ENTRY. Zero in the demo loop,
 * eight or more under the six-level movie from frame 2115, so it takes
 * $1953E's shape: no routines.rhai row, an oracle_effects row on the
 * movie, and cycles_planted for the cost.
 *
 * THREE ARGUMENTS WENT, as with $285B0: $18F52 loads $4003BC and
 * $18F70 loads $1F0E2, both immediates, and only the bank and the id
 * are pushed. Both cells were already in the map.
 *
 * AND THE FIXTURES WERE WRONG, which is what this cost to land.
 * test_setup.c staged FOUR separate display queues where the machine
 * has one, each holding index 0 with its own table pointing slot 0 at
 * its own entry record. That only worked because sis_unqueue took the
 * queue as an argument and could be handed a private copy per caller -
 * the exact tautology dropping a base removes. See the note in
 * tests/test_setup.c. */
__attribute__((section(".rom3_shim"))) int32_t rom3_18f46(int32_t bank,
                                                          int32_t iden)
{
    return sis_unqueue((int)bank, (int)iden);
}

/* THE t789 MOVEMENT FAMILY: $19460, $193D8, $1937C and $19976. All four
 * are movie-only - zero attract entries, the window from frame 9183,
 * the same one $1953E uses - so none gets a routines.rhai row and the
 * cost comes from cycles_planted.
 *
 * ONE CHANGE, NOT FOUR, because the arguments cascade. $1937C passes
 * `rec` and `t0` down to the other two, and both of those load their
 * tables as immediates ($193E8, $1949C), so dropping theirs forced
 * dropping its. Then sis_retry12 and sis_retry9 lost `t->mem` and
 * finally `t` itself - the compiler found both, -Wunused-parameter
 * first - and struct sis_foe is now unread by either.
 *
 * WHAT IT ADDED TO THE RECORD: `facing` at +$26, which $19976 reads
 * TWICE to index sis_stepx and sis_stepy. Indexing two tables is what
 * says the byte is a direction rather than a distance, and $1969A's
 * `cmpi.b #$10,$26(a2)` is the stopped sentinel sis_retry12 writes
 * after twelve misses. +$27 is still unknown. */
__attribute__((section(".rom3_shim"))) int32_t rom3_19460(int32_t x,
                                                          int32_t y)
{
    return sis_bitmap((int16_t)x, (int16_t)y);
}

__attribute__((section(".rom3_shim"))) int32_t rom3_193d8(uint32_t rec,
                                                          int32_t x,
                                                          int32_t y)
{
    return sis_foe_overlap((const struct sis_t789_rec *)(const void *)ROM3_SLOT(rec),
                           (int16_t)x, (int16_t)y);
}

__attribute__((section(".rom3_shim"))) int32_t rom3_1937c(uint32_t rec)
{
    return sis_collide((const struct sis_t789_rec *)(const void *)ROM3_SLOT(rec));
}

__attribute__((section(".rom3_shim"))) void rom3_19976(uint32_t rec)
{
    sis_stepvel((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

/* $1960E, $1973C AND $194BA: wander, chase, and the mode switch that
 * routes between them. The rest of the t789 movement family, and the
 * three that emptied struct sis_foe out completely.
 *
 * EIGHT FIELDS, NONE OF THEM THIS FAMILY'S. The two step tables and
 * the solid map are $19976's and $19460's immediates; the record array
 * is $193E8's; the slot base and the count word were already named
 * cells that sis_seek now reads directly; and the RNG seed is the rand
 * routine's own absolute at $13AA2, which sis_rng names. rom3.c's own
 * wiring had every one of those addresses written out as a literal -
 * so the wiring was right about the addresses all along and wrong only
 * about whose they were.
 *
 * AND IT COST $1912C ITS CONTEXT. struct sis_1912c held exactly one
 * field, a struct sis_foe * for sis_facing, so that routine - already
 * substituted - now takes nothing and can no longer be DECLINED. The
 * pending list in sis_10fce is one shorter, which is the second time
 * that has happened for this reason after $189E2. */
__attribute__((section(".rom3_shim"))) void rom3_1960e(uint32_t rec)
{
    sis_jitter((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

/* $198BC READ 2.15x AND THE PORT WAS INNOCENT. Worth keeping because
 * of how the figure was cleared rather than because of the figure.
 *
 * $198BC came in at 2.15x against its sibling $19692's 0.79x - the
 * same search with a nine-round budget instead of twelve. -O2 moved it
 * by 22 cycles, so not codegen. Reading $0198C4 through $019974 beside
 * sis_retry9 found no structural difference either: the $10 facing
 * guard, the position save, the kind-7 step of 1 or 4, the `subq.b
 * #4`, the `(b & 3)` gate, the `& $0F` wrap, the compare against the
 * saved facing, the `#$09` bound, and the position restore on EVERY
 * exit including success - $019968 and $32C44 store the same two
 * longs. And $19692 ruled out the shared callees by using them at
 * 0.79x.
 *
 * COUNTING THE ROUNDS IS WHAT FOUND IT, which reading more code never
 * would have: 20 rounds for Atari against 0 for ours, with the record
 * pointer printing as $0. cycles_planted.rhai planted a return sentinel
 * and NO ARGUMENTS - correct for $1912C and $1844A, which take none,
 * and silently wrong for every routine here that takes a record. Both
 * sides got the same garbage, so the harness looked honest; a ratio
 * between two garbage paths is still not a measurement.
 *
 * WITH A REAL RECORD PLANTED, $198BC is 0.80x, $1973C 0.82x and $194BA
 * 0.88x. The harness takes `args` now. The general lesson is the one
 * the fixtures keep teaching from the other direction: a measurement
 * that both sides agree on can still be measuring nothing. */

/* THE TWO PLACEMENT SEARCHES, substituted to find out where $1973C's
 * cost is. sis_seek measured 1.89x and -O2 moved it by 22 cycles, so
 * the figure is structural rather than codegen - and its whole body
 * past the slot scan is one call to sis_retry9, whose own body is nine
 * rounds of sis_stepvel and sis_collide. Measuring these two separates
 * the scan from the search. Both take one record and no context,
 * which $19696 and $198BE confirm. */
__attribute__((section(".rom3_shim"))) void rom3_19692(uint32_t rec)
{
    sis_retry12((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

__attribute__((section(".rom3_shim"))) void rom3_198bc(uint32_t rec)
{
    sis_retry9((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

__attribute__((section(".rom3_shim"))) void rom3_1973c(uint32_t rec)
{
    sis_seek((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

__attribute__((section(".rom3_shim"))) void rom3_194ba(uint32_t rec)
{
    sis_facing((struct sis_t789_rec *)(void *)ROM3_SLOT(rec));
}

/* $1778E: publish a record's point to the display pair and pack the
 * scroll long back into the record's own +$28.
 *
 * THE CHEAPEST SHIM SINCE $121A6, AND NONE OF THE WORK WAS HERE. The
 * port was already typed on struct sis_rec_head, already took no base,
 * and already reached the support block and sis_h97e absolutely - all of
 * that happened while other routines were being substituted. $17792
 * agrees on the shape: one record off the stack, and $17796/$1779C
 * load $400692 and $400690, which are sis_pub_y and sis_pub_x.
 *
 * THE PARAMETER IS THE PREFIX ON PURPOSE. It runs on acid records and
 * on actor records, and +$28 is `clear_28` in both - so the argument is
 * what the two kinds share and the write is an offset from it, which is
 * the note at the write itself. */
__attribute__((section(".rom3_shim"))) void rom3_1778e(uint32_t rec)
{
    sis_1778e((const struct sis_rec_head *)(const void *)ROM3_SLOT(rec));
}

/* $1D1EC AND $1D242: the acid mover and its stepper, the pair whose
 * contexts emptied out and took four other structs with them.
 *
 * WHAT WENT. struct sis_acidmove and struct sis_acidstep held the same
 * four fields: `mem` was ours, `slot` is the record $1D1EE and $1D246
 * read off the stack, and `base`/`cnt_addr` are the PLAYER table and
 * its count, which the Ghidra decompile of $1D242 shows as
 * `&DAT_00400018` and `_DAT_00400396` - absolutes inside the routine.
 * Several fixtures were already spelling those two as SIS_SLOTS_ADDR
 * and SIS_NSLOTS_ADDR, which is how sure the addresses were.
 *
 * AND WHAT WENT WITH THEM: struct sis_1725a held one sis_acidmove, so
 * $1725A's shim lost its pointer and its wrapper - slots.h had the
 * cost of that wrapper at 77 cycles on a routine the ROM does in 69 -
 * sis_acidall and $17230 stopped being declinable, struct sis_17346's
 * `.move` member went, and TWO hand-written fieldwise copies written
 * to dodge the struct-copy memcpy could simply be deleted. The better
 * fix for a copy that must happen is for the thing being copied to
 * stop existing. */
__attribute__((section(".rom3_shim"))) void rom3_1d1ec(uint32_t rec)
{
    sis_acidmove((struct sis_acid_rec *)(void *)ROM3_SLOT(rec));
}

__attribute__((section(".rom3_shim"))) void rom3_1d242(uint32_t rec)
{
    sis_acidstep((struct sis_acid_rec *)(void *)ROM3_SLOT(rec));
}


/* $2BC5C IS NOT A CANDIDATE, AND NOT FOR ANY OF THE USUAL REASONS. It
 * is the densest unsubstituted entry in the set - 462 attract calls
 * from frame 312 - it takes one word and no context, and it was
 * written, substituted and measured here before being backed out: 60
 * calls agreed on arguments, reads, writes and answer, at 0.86x, 259
 * cycles against the ROM's 303. None of that was the problem.
 *
 * ITS OWN ADDRESS IS PART OF WHAT IT DOES. The routine drives the
 * Slapstic, and the chip switches the bank the routine itself lives
 * in, so moving the body to $3042A changes what is mapped while it
 * runs. Every other substitution so far has been address-indifferent,
 * which is exactly why this one is worth a note rather than a retry -
 * nothing in substitute.py, the census or ab_sub can see the
 * difference, and all three said yes.
 *
 * The routine is also expected to MOVE later for reasons of its own, so
 * even a correct substitution would be relocated out from under. Revisit
 * after that move, not before; the port itself is understood and the
 * measurement above is the one that will be wanted. */

/* THE CALIBRATION SHIM, and not a port of anything. $160F6's own code,
 * reached after burning 100 nops - 4 cycles each on the 68010, so about
 * +400 against the ROM's 755. SEMANTICALLY IDENTICAL BY CONSTRUCTION
 * and CYCLE-DIFFERENT BY CONSTRUCTION, which is what the snapshot
 * oracle needs to validate its masks rather than its plumbing:
 * oracle_null.rhai compares the ROM against itself, so both sides cost
 * the same and nothing in the cycle-derived category ever differs. Run
 * against this instead, every must-match category must stay green
 * while clock, the clock tree, the watchdog and command_pending all
 * move. If a RAM byte or a callee-saved register differs, the mask is
 * wrong - there is no other candidate, because the code that ran is
 * the ROM's.
 *
 * WRITTEN AS FILE-SCOPE ASM because it must not build a frame: the
 * oracle plants a call with the ROM's own stack - sentinel return
 * address, then the two arguments - and the jump has to reach $160F6
 * with A7 exactly as it found it. Nops rather than a dbra loop so the
 * burn has no register effects at all; a counter would land in a
 * register the ABI tiering has an opinion about and muddy the one
 * thing this instrument exists to isolate.
 *
 * NOT SUBSTITUTED, AND IT CANNOT BE: the redirect list is cut from
 * `nm` matching rom3_[0-9a-f]*$, and `slow160f6` is not hex, so this
 * symbol is invisible to tools/substitute.py by construction. It is
 * reachable only by a planted call.
 *
 * THE SECTION NAME CARRIES A SUFFIX ON PURPOSE. rom3.ld gathers
 * `KEEP(*(.rom3_shim))` BEFORE `KEEP(*(.rom3_shim.*))`, and the C
 * shims all force the unsuffixed name, so a raw `.section .rom3_shim`
 * here sorted ahead of every one of them and took $30000 - the window
 * base, which exists to hold an rts so that a stray jump there
 * returns instead of landing inside a shim. With the suffix this is
 * gathered last and the base keeps its rts. */
__asm__(
    ".section .rom3_shim.slow160f6,\"ax\"\n"
    ".globl rom3_slow160f6\n"
    ".type rom3_slow160f6,@function\n"
    "rom3_slow160f6:\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    nop\n"
    "    jmp 0x160f6:l\n"
    ".size rom3_slow160f6,.-rom3_slow160f6\n"
);

/* $160D4: re-target a marble. Nine instructions, one stack argument,
 * no answer.
 *
 * ONE LONG AND NO BASE: `move.l A2,-(SP)` then `movea.l (0x8,SP),A2`
 * at $160D6, and every cell it touches is inside that record - the
 * mode byte at +$1A, and the +$68 long it sets to $70000. The port
 * already ignored the `mem` it was handed, with a `(void)mem` as the
 * first line of the body, so dropping it removed a parameter nothing
 * had ever read and left a bare jmp.
 *
 * NOT A LEAF: it calls $15D10, which is substituted too, so this puts
 * sis_retarget AND sis_nearest on the path at one call site. That is
 * the same arrangement $1605C has with its two callees, and it means a
 * defect in either surfaces here.
 *
 * MOVIE-ONLY, MEASURED: the census over the 15457-frame playthrough
 * reports attract none, movie 6 from frame 1595. So no ab_sub row is
 * possible - attract never enters it, and two builds drift on a played
 * game - and check-effects plus check-cycles-planted are its gates. */
__attribute__((section(".rom3_shim"))) void rom3_160d4(uint32_t rec)
{
    sis_retarget((struct sis_marble_rec *)(void *)ROM3_SLOT(rec));
}

/* $2648C IS NOT SUBSTITUTED AND NOW CANNOT USEFULLY BE, which is a
 * better reason than the one that used to stand here.
 *
 * IT HAS EXACTLY ONE CALLER: $29CCE, at $29E94, inside the spawn-4
 * arm behind `+$18 == 1 && +$58 == $0A`. $29CCE is substituted, so
 * that call is a C call to sis_republish and the ROM's $2648C entry is
 * STRUCTURALLY UNREACHABLE - coverage migrated to the caller, the way
 * it does whenever a caller lands. A redirect here would patch an
 * entry nothing can arrive at.
 *
 * THE OLD NOTE SAID "UNVERIFIABLE" and cited the census: zero entries
 * in attract and zero in 15457 frames of a full playthrough. That was
 * true and is no longer the point. Reach is not the only way to
 * validate a port - planting proves cost without it, and the host
 * vector covers the arithmetic - but an unreachable ENTRY is a
 * different thing from an unmeasured one, and this is the former.
 *
 * The port is clean regardless: it takes a struct sis_rec_head and
 * reads the three longs the ROM reads for itself. */

/* $15884: the death jingle.
 *
 * NO ARGUMENTS AT ALL, which is rare enough to say plainly: the
 * decompile is `FUN_00015884(void)` - two calls to $158AC around a
 * compare of $400394 as an absolute - so the shim is a bare jsr with
 * nothing to pass. The port asked for four, `mem`, `dis`, `latch` and
 * `lvl`, and every one was a cell the map names.
 *
 * EIGHTEEN CALL SITES, the most of any candidate, and each was
 * fetching this routine's own constants to hand back to it. Dropping
 * them cascaded once: arm15_down in slots.c lost its context, and
 * with the context gone its remaining `mem` and slot offset were a
 * base and an offset for a record sis_orient already wanted typed.
 *
 * IT IS ALSO WHAT $1BC88 WAS WAITING ON. That routine cannot drop
 * `mem` while it calls something that still takes one, and ROM3 drops
 * mem - so this had to land first. */
__attribute__((section(".rom3_shim"))) void rom3_15884(void)
{
    sis_diesound();
}

/* $15BD0: the slot kill, and the end of struct sis_kill.
 *
 * THREE ARGUMENTS, READ OFF THE STACK, and the disassembly fixes both
 * the order and the widths. After `movem.l {A2 D3 D2}` pushes three
 * longs, $15BD4 takes the record from `(0x10,SP)`, $15BD8 takes the
 * GRANT flag from `(0x17,SP)` and $15BDC the CLEAR flag from
 * `(0x1B,SP)` - the low byte of each of two longs - so the order is
 * (record, grant, clear) and this shim's is too. sis_killslot takes
 * them the other way round because that is the order its body uses.
 *
 * SEVEN WIRED ADDRESSES BECAME ZERO. The context carried `q`, `t1`,
 * `accflag`, `t2`, `t3`, `cnt` and `base`; the first five left with
 * sis_unqueue and sis_award when those reached their own immediates,
 * and the last two are right here in the instruction stream -
 * `movea.l #0x400018,A2` at $15C02 and `cmp.w (0x00400396).l` at
 * $15C38. Four wiring sites and five fixtures were transcribing what
 * the routine already knew.
 *
 * THE SWEEP IS AN ARRAY WALK, NOT A STRIDE. $15C2A adds $E2, which is
 * sizeof(struct sis_player_rec) - records.h asserts it - so the port
 * increments a typed pointer and the arithmetic goes away.
 *
 * THE BYTE COUNTER IS WHY THIS IS NOT `i != n`. $15C32 is `addq.b`,
 * ext.w'd at $15C36 before the compare, so the ROM's counter spans
 * -128..127 and a count above 127 would never terminate. `i < n`
 * agrees on every value the count word actually takes and terminates
 * on the rest; n = 0 falls straight through in both. */
__attribute__((section(".rom3_shim"))) void rom3_15bd0(uint32_t rec,
                                                       int32_t grant,
                                                       int32_t clear)
{
    sis_killslot((struct sis_rec_head *)(void *)ROM3_SLOT(rec), (int)clear,
                 (int)grant);
}

/* $1BC88: the proximity swap, and what $15884 and $15BD0 were for.
 *
 * ONE ARGUMENT, A RECORD. `FUN_0001bc88(int *param_1)` returning a
 * word, against a port that took five. The other four were all this
 * routine's own reads: the published triple at $400690..$400694 as
 * absolutes, the two player bases as `#$00400018` and `#$004000FA`
 * immediates, the sound pair, and the $24AC6/$24AD6 tables as
 * `#$00024AC6` and `#$00024AD6`.
 *
 * THE SHIM STILL PASSES TWO. sis_pairswap's tail hands the candidate
 * record and a literal 2 to $25BAE, which is all $25BAE takes on the
 * machine, and sis_rspawn has not been converted, so
 * `mem` and the respawn context travel one more hop to reach it. They
 * are $25BAE's arguments; ROM3_MEM is zero on the board, which is why
 * the record pointer and the offset sis_rspawn wants are the same
 * number there. sis_board_respawn is the same wiring rom3_15a12 takes.
 *
 * THIS IS WHY THE OTHER TWO WENT FIRST. $1BC88 calls $15884, $15BD0,
 * $158AC and $160D4, and a routine cannot drop `mem` while a callee
 * still takes one - ROM3 drops mem, so the leaves had to land first.
 * All four are substituted now and this one reaches them as C calls. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1bc88(uint32_t rec)
{
    return sis_pairswap((struct sis_marble_rec *)(void *)ROM3_SLOT(rec),
                    &sis_board_respawn);
}

/* $25E7C: the velocity fold, and the end of a decline.
 *
 * TWO ARGUMENTS: `FUN_00025e7c(uint *param_1, char param_2)`, a record
 * and a mode. The port took four, and the fourth was a WHOLE struct
 * sis_shell - thirty-three fields then - carrying the single `eef8` this
 * routine reads. $25EE4 and $25EF6 both reference $1EEF8 as an
 * immediate and the map already had it as the rescale curve, because
 * $261BC reads the same table.
 *
 * THE CONTEXT WAS DECLINED AND THE DECLINE WAS A BUG. Wiring thirty-
 * three fields for one was expensive enough that board_rsp.c and this
 * file both carried `.d = NULL` at first, which skipped the fold
 * entirely; $14E92's catch scan sets mode 2 with the marble's own
 * velocity already copied in, so a collision sent Marble Munchers
 * flying past every green differential and the $14966 substitution was
 * reverted in 212e44a. Dropping the argument deletes the pointer, both
 * decline witnesses, the null guard in foe_step and the host case that
 * asserted the decline - there is nothing left that can be declined.
 *
 * A HEAD AND NOT A FULL RECORD: +$00 and +$04 are all it touches. */
__attribute__((section(".rom3_shim"))) void rom3_25e7c(uint32_t rec,
                                                       int32_t mode)
{
    sis_velfold((struct sis_rec_head *)(void *)ROM3_SLOT(rec), (int)mode);
}

/* $175C8: the type-$0E sweep.
 *
 * ONE REAL ARGUMENT: `FUN_000175c8(int param_1)` returning a word.
 * `tab175c` and `n175c` were the flat literal $401482 and the trip
 * count 7; `g690` and `g692` the display block's pub_x and pub_y read
 * as absolutes; `lvl` the level word that gates the whole routine.
 *
 * THE SWEPT ARRAY IS INSIDE sis_cells AND CANNOT BE ITS OWN CELL -
 * memmap.py says so - so t6g.c spells it SIS_DRIVEREC_ADDR + $9E6, which
 * is where $56 x 25 drive records and four $60 Marble Munchers end.
 * sis_extab_t0e, the ROM pointer table at $1F07A, independently
 * attests both ends: seven pointers, $401482 through $40160E on a $42
 * stride, and $42 is sizeof(struct sis_acid_rec).
 *
 * `rsp` rides one more hop to sis_rspawn; see rom3_1bc88. `mem` did
 * too and is gone, $25BAE taking the record now. */
__attribute__((section(".rom3_shim"))) int32_t rom3_175c8(uint32_t rec)
{
    return sis_acidhit((struct sis_marble_rec *)(void *)ROM3_SLOT(rec),
                     &sis_board_respawn);
}

/* $1881C: the level-3 tile match, and the first of these with NOTHING
 * left to pass but the record.
 *
 * `FUN_0001881c(int *param_1)` returning a byte. The port took three
 * and the third carried five fields, every one an absolute: `tab1881`
 * and `n1881` were the literal $401650 and the trip count $24 - the
 * $10 row records inside sis_cells at +$BB4, which struct sis_row_rec
 * types exactly (timer at +$2, tile_x/tile_y at +$4/+$5, height at
 * +$6); `g697` and `g699` the LOW BYTES of the display block's tile_x
 * and tile_y words; `en760` the byte this commit named sis_ram_760,
 * whose seven xrefs all agree it is one byte.
 *
 * `randst` IS $4003A6 AND IT CALLS sis_rand, NOT A LOCAL COPY. $13A98
 * reads and writes that cell absolutely, so the state round-trips
 * through the map rather than through a context field.
 *
 * IT NEEDS NO `mem`: $25BAE is not on its call list - only $13A98 and
 * $158AC are, and both are substituted. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1881c(uint32_t rec)
{
    return sis_gatehit((struct sis_marble_rec *)(void *)ROM3_SLOT(rec));
}

/* $29CCE HAS NO SHIM, AND IT IS THE ONE THAT IS NOT ABOUT REACH.
 *
 * It is the most reachable routine in this family - the census puts it
 * at >=8 hits from frame 378 under attract, and every session runs it
 * - so unlike $1CD00 and $25DF6 a redirect here WOULD be checked. The
 * port is converted: eight fields left struct sis_proxwalk for the
 * absolutes they always were, and only `t` and `script` remain.
 *
 * TWO THINGS BLOCK IT AND BOTH ARE $25BAE's. First, sis_proxwalk still
 * takes `mem` because it forwards to sis_rbab2, sis_rground,
 * sis_ranim, prox_spawn4 and $1CD00, every one of which still wants a
 * base and a respawn context. Second, the context it would have to
 * wire holds a struct sis_respawn BY VALUE, and a static initialiser
 * cannot copy sis_board_respawn into it - the fix is a BOARD_RESPAWN
 * initialiser macro, the way $13068 got BOARD_DRIVE, and a struct
 * assignment is not an option because it lowers to memcpy, which
 * rom3.ld has no libc to resolve.
 *
 * THE SECOND HALF IS FIXED AND THE FIRST IS HARMLESS. Making the
 * forward a POINTER - which is all it ever was in effect - costs
 * nothing and turns the wiring into two lines; see collide.h. `mem`
 * stays until $25BAE is converted, and ROM3_MEM is zero, so the
 * record pointer and the offset the forwards want are the same number
 * here. */
static const struct sis_script rom3_s29_script = BOARD_SCRIPT;

static const struct sis_proxwalk rom3_s29 = {
    .t = { .rsp = &sis_board_respawn },
    .script = rom3_s29_script
};

__attribute__((section(".rom3_shim"))) void rom3_29cce(uint32_t rec)
{
    /* THE SHIM'S ARGUMENT IS ATARI'S: an address the ROM left in a
     * register, so it stays a uint32_t at the boundary and becomes the
     * marble record on our side of it. */
    sis_proxwalk((struct sis_marble_rec *)(void *)ROM3_SLOT(rec), &rom3_s29);
}

/* $25DF6: the trackball impulse.
 *
 * ONE ARGUMENT: `FUN_00025df6(int *param_1)`. `g6a4` and `g6a6` are
 * the display block's gdelta_0 and gdelta_1, and the level word -
 * which picks whether the impulse is added or subtracted - is $400394
 * read as an absolute.
 *
 * ATTRACT CANNOT REACH IT, AND THAT IS NOT A REASON TO WITHHOLD THE
 * REDIRECT. Its one caller is $121B8 at $1280E, behind
 * `primary && state390 != 1`: attract enters $121B8 113 times by
 * frame 662 and this routine zero times, because attract has nobody
 * at the controls. So there is no ab_sub row to write and a planted
 * cost row would time an arm no frame on this path takes. The host
 * vectors cover both signs of the level branch, and the game itself
 * covers the rest - an unmeasured redirect on a converted routine is
 * not the same thing as an unverified one. */
__attribute__((section(".rom3_shim"))) void rom3_25df6(uint32_t rec)
{
    sis_slopepush((struct sis_rec_head *)(void *)ROM3_SLOT(rec));
}

/* $1CD00: the plane collision, tube-gated.
 *
 * THREE ARGUMENTS: `FUN_0001cd00(int *param_1, int param_2,
 * char param_3)` - the record, the drive record the caller's walk is
 * on, and the plane-group index. `mem` and `rsp` ride on to $25BAE,
 * the way rom3_1bc88's do.
 *
 * ITS REACH IS A TUBE, which docs/reachability-census.md settled: the
 * only caller is $29CCE, which runs in every session from frame 378,
 * but all eight call sites sit behind a marble going THROUGH a plane
 * group of its own, and none of the recordings on disk leaves level
 * 1. The census reports zero attract entries. f0 through f6 drive the
 * bounce, slide and destroy arms on the host; the board will have
 * something to say when a tube recording exists. */
__attribute__((section(".rom3_shim"))) int32_t rom3_1cd00(uint32_t rec,
                                                          uint32_t drv,
                                                          int32_t idx)
{
    return sis_planehit((struct sis_marble_rec *)(void *)ROM3_SLOT(rec),
                    (const struct sis_rec_head *)(const void *)ROM3_SLOT(drv),
                    (uint32_t)idx, &sis_board_respawn);
}

/* $1BAB2: publish a record's point and rebuild the heights when the
 * tile under it moved.
 *
 * ONE ARGUMENT, a record pointer at $1BAB6 (`movea.l (0xc,SP),A1`),
 * and the six cells the port threaded through struct sis_respawn are
 * instruction literals in the display block. No `mem`, no context,
 * and the publish helper below it takes nothing at all - so this
 * shim is the stack-to-pointer conversion and nothing else.
 *
 * THE RECORD HEAD IS THE TYPE because the routine only reads pos_x,
 * pos_y and ground. Its six ROM callers hand it three different
 * kinds - $15A12 a marble, $251DE a player, $29CCE whichever the
 * type switch is on - and the shared prefix is what they agree on. */
__attribute__((section(".rom3_shim"))) void rom3_1bab2(uint32_t rec)
{
    sis_rbab2((const struct sis_rec_head *)(const void *)ROM3_SLOT(rec));
}

/* $1BB08: the same publish without the Z word or the rebuild.
 *
 * SEVEN INSTRUCTIONS, and every address in them is a literal. struct
 * sis_1bb08 is gone with this one: its `g690`, `g692` and `disp` were
 * $400690, $400692 and the quantize block, which $1BB10, $1BB1A and
 * $1BB50 name themselves. */
__attribute__((section(".rom3_shim"))) void rom3_1bb08(uint32_t rec)
{
    sis_1bb08((const struct sis_rec_head *)(const void *)ROM3_SLOT(rec));
}

/* $1B9CC: the scroll tracker - invalidate the tile pair on the flag,
 * publish, pack the display delta over the height fold, and shift the
 * three-entry history when the pair is new.
 *
 * TWO ARGUMENTS AND THE SECOND IS A BYTE. $1B9D0 reads the record off
 * the frame and $1B9D4 reads `move.b (0x1f,SP),D0b` - the low byte of
 * the pushed long - so the shim takes a long and the port a plain
 * int, with the truncation where the ROM does it.
 *
 * ITS FIVE CELLS ARE LITERALS, $1B9D8 loading $400690 straight into
 * A3, so there is no context. struct sis_scroll_rec is the argument
 * type because the routine reaches the history triple at +$1E and the
 * class byte at +$58, both past the shared prefix; records.h carries
 * the cross-kind asserts that make that overlay honest, because
 * $15A12 hands it a marble record and five other callers a player. */
__attribute__((section(".rom3_shim"))) void rom3_1b9cc(uint32_t rec,
                                                       int32_t flag)
{
    sis_rscroll((struct sis_scroll_rec *)(void *)ROM3_SLOT(rec),
                (int)(uint8_t)flag);
}

/* $2BC5C HAS NO REDIRECT, AND IT IS THE ONE ROUTINE WHOSE EFFECT IS
 * THE BANKING ITSELF. It ranks first on every cheap measure - zero
 * context, one scalar argument read as `move.w (0xa,SP),D2w`, 462
 * entries from frame 312, the densest attract window of any candidate
 * - and `make candidates` offers it ahead of everything for exactly
 * those reasons. It was substituted, measured, and withdrawn.
 *
 * WHAT IT DID TO THE REST OF THE BOARD. The shim worked: 60 ab_sub
 * calls agreed on arguments, reads, writes and answer, and ab_cycles
 * read 1.00x, 303 ROM cycles against 305. FOUR UNRELATED ROWS BROKE
 * AT THE SAME TIME - $1AA38 differed on 1 of 25 calls, $28C38 could
 * pair only 4 of 60 by state, and $12886 and $26B66 were NEVER
 * REACHED by the substituted set at all. That last pair is the
 * telling one: not a divergence in a comparison but the game going
 * somewhere else. All four pass with the redirect removed, checked
 * one at a time.
 *
 * WHY IT IS DIFFERENT FROM EVERY OTHER PORT. src/membus.h's note is
 * right that the Slapstic is transparent to C and that a banked read
 * is an ordinary read - for code that happens to live in a banked
 * socket. This routine's PURPOSE is the window sequence: $2BC68 reads
 * $080000, $2BC74 $086984, and which of them it touches depends on
 * bits 0, 1, 4 and 7 of its argument. Issuing those reads from the
 * ROM3 chip is not the same act as issuing them from Atari's, and the
 * four broken rows are what that difference costs.
 *
 * SO THE RULE IS NARROW: a routine may live in ROM3 and touch banked
 * memory freely, and may not live in ROM3 if the banking is what it is
 * FOR. $2BC5C is the only routine in the inventory that qualifies.
 * The port stays, with its own host vectors and 1.00x measured; the
 * entry stays Atari's. */

/* $17CB8: the proximity scan over the three record arrays.
 *
 * FOUR LONGS AND THE FIRST ONE IS AN IDENTITY. $17CBC reads it whole
 * into D4 and $17CDA is `cmpa.l D4,A1`, which is the routine's ONLY
 * use of it: the player walk skips the entry whose address matches and
 * no field of the record is ever read. So the port takes a bare
 * struct sis_rec_head * - enough to say which kinds may be passed,
 * without claiming the routine looks inside one.
 *
 * THE OTHER THREE ARE LOW WORDS of pushed longs - $17CC0 and $17CC4
 * read `move.w (0x26,SP)` and `(0x2a,SP)` - so the shim takes longs
 * and the port narrows, which is where the ROM narrows.
 *
 * TWELVE CALL SITES, the most of any candidate, and no context at all:
 * the three arrays were always this routine's own, reached as
 * $400018 on the player stride, sis_marbrec on the marble stride and
 * sis_cells + $866 on $60 for the four type-4 records. The five
 * context fields those used to arrive as went when the map named
 * them. */
__attribute__((section(".rom3_shim"))) int32_t rom3_17cb8(uint32_t rec,
                                                          int32_t x,
                                                          int32_t y,
                                                          int32_t r)
{
    return sis_rprox((const struct sis_rec_head *)(const void *)ROM3_SLOT(rec),
                     (int)(int16_t)x, (int)(int16_t)y, (int)(int16_t)r);
}

/* $2637A: the nearest same-group respawn point, walking forwards.
 *
 * ONE ARGUMENT, A PLAYER RECORD, read at $26382 as
 * `movea.l $8(A6),A2`. The three fields it reaches off it are named
 * now - respawn_group at +$1D, which $2639A reads signed, and the
 * search tile pair at +$32 and +$34 - so there is no slot offset and
 * no `mem`.
 *
 * ITS FIVE CONTEXT CELLS WENT EARLIER. The level word and the per-
 * level table were `state` and `tab1e`, and the three result cells
 * sis_respawn_x, sis_respawn_y and sis_respawn_attr; the table itself
 * stopped being six big-endian longs at $1EF1A when the respawn lists
 * became C. */
__attribute__((section(".rom3_shim"))) void rom3_2637a(uint32_t rec)
{
    sis_rnear((const struct sis_player_rec *)(const void *)ROM3_SLOT(rec));
}

/* $262B2: the spawn-point search, walking the same table backwards.
 *
 * ONE ARGUMENT AND THE SAME RECORD. It clears the three result cells,
 * calls $2637A first, and only walks if that left the attr sentinel at
 * $FF - so the two are one search in two passes and share a shim
 * shape. The reverse walk ends one BEFORE the array, which is why its
 * bound is a pointer comparison against `first - 1` and not a count. */
__attribute__((section(".rom3_shim"))) void rom3_262b2(uint32_t rec)
{
    sis_rfind((const struct sis_player_rec *)(const void *)ROM3_SLOT(rec));
}

/* $1BB28: publish a row record's tile pair, then quantize.
 *
 * ONE POINTER AND TWO BYTES OFF IT. $1BB28 reads the pointer from the
 * frame and $1BB2C and $1BB3A take `move.b (0x4,A0)` and `(0x5,A0)`,
 * each sign-extended and shifted left 3 - so it is a struct
 * sis_row_rec, whose tile_x and tile_y records.h already asserts at
 * exactly those offsets. sis_spawn3 agrees from the caller's side: it
 * fills +$4 and +$5 from its t8 and t9 tables on a $10 stride.
 *
 * `disp` WENT EARLIER, with sis_pubsplit's argument: the quantize
 * below it names all seven of its cells itself. */
__attribute__((section(".rom3_shim"))) void rom3_1bb28(uint32_t rec)
{
    sis_pubrec((const struct sis_row_rec *)(const void *)ROM3_SLOT(rec));
}

/* $1924E: the level-4 marble capture scan.
 *
 * ONE ARGUMENT, A PLAYER RECORD, read at $19252 as
 * `movea.l (0x18,SP),A2` - $18 because the prologue pushed five
 * registers. +$1B is spawn_attr, +$6A is the catch tally that $19348
 * bumps by three, and $19350/$1935C push A2 itself straight on to
 * sis_award and sis_accum, so there is no slot offset and no `mem`.
 *
 * ALL NINE CONTEXT FIELDS WENT WITH IT, and six of them named cells
 * the routine loads as immediates or the map already names: $400394
 * at $19258, $401890 at $1926C, the $400690/$400692 display pair at
 * $19292 and $192B0, the sound seam and the score-request flag. The
 * last two, the award tables, had no reader in the body at all -
 * sis_award and sis_accum reach their own. */
__attribute__((section(".rom3_shim"))) void rom3_1924e(uint32_t rec)
{
    sis_snatch((struct sis_player_rec *)(void *)ROM3_SLOT(rec));
}

/* $19D94: the level-4 hole trigger, sis_snatch's twin.
 *
 * ONE ARGUMENT AND THE SAME SHAPE. $19D98 is `movea.l (0x18,SP),A2`
 * behind the same five-register prologue, and the two writes it makes
 * through that pointer are the mode at +$1A and the byte at +$57.
 *
 * ITS SIX FIELDS WERE ALL CONSTANTS: $19D9E is
 * `cmp.w (0x00400394).l,D0w`, $19DA8 is `movea.l #0x4019f8,A3`, the
 * four box compares at $19DDC through $19DF4 name $400690 and $400692
 * absolutely, and the sound seam is a map cell. */
__attribute__((section(".rom3_shim"))) void rom3_19d94(uint32_t rec)
{
    sis_holes((struct sis_player_rec *)(void *)ROM3_SLOT(rec));
}

/* $14E92: the caught-by-enemy scan, the third of this family.
 *
 * ONE ARGUMENT, read at $14E9A as `movea.l (0x8,A6),A2` - off A6
 * rather than SP because this one LINKS, reserving eight bytes of
 * frame for the four box edges it compares against. The frame is the
 * routine's own and no caller sees it.
 *
 * ITS SIX FIELDS WERE ALL CONSTANTS: $14E9E holds $400394, $14EE8
 * holds $401302, $14EB8/$14EC4/$14ED4 read $400690, $400692 and
 * $400694, and $1503A/$15042 read $400684 and $400688 - which is
 * save_x and save_y, the pair the context called `disp` and pointed
 * at a block base instead.
 *
 * IT RETURNS A VALUE AND THE CALLER USES IT: w121b8.c calls
 * sis_rbab2 on a nonzero, so the shim forwards D0. */
__attribute__((section(".rom3_shim"))) int rom3_14e92(uint32_t rec)
{
    return sis_caught((struct sis_player_rec *)(void *)ROM3_SLOT(rec));
}

/* $25BAE: the spawn planter, sub-op 2, 9 or the full setup 4.
 *
 * TWO ARGUMENTS AND BOTH ARE READ OFF THE FRAME: $25BB0 takes the
 * record at `(0x8,SP)` and $25BB4 the sub-op BYTE at `(0xf,SP)` - the
 * low byte of a pushed long, which is why the shim narrows through
 * int8_t the way rom3_12f44 does.
 *
 * ITS FOUR CONTEXT FIELDS ARE GONE: $25BF2 and $25C1C plant $20FDE
 * and $21062 as immediates, and `dis`/`latch` are the sound seam's map
 * cells. What is left of struct sis_respawn here is one forward -
 * sis_rsetup keeps it for sis_scriptereq's sub-context - which is why
 * sis_board_respawn still appears.
 *
 * FOUR ROUTINES LOST THEIR `mem` BEHIND THIS ONE, each of which had
 * carried a base for this call and nothing else: sis_pairswap, sis_planehit,
 * sis_acidhit and sis_ranim's callers. Their headers had all said so. */
__attribute__((section(".rom3_shim"))) void rom3_25bae(uint32_t rec,
                                                       int32_t sub)
{
    sis_rspawn((struct sis_player_rec *)(void *)ROM3_SLOT(rec),
               (int)(int8_t)sub, &sis_board_respawn);
}
