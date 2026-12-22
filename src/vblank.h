/* Sisyphus VBLANK publish chain.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The routines $28788 runs every frame, reached from the VBLANK
 * slot at $10006 through $10116. tests/phosphor/probe_boot.rhai
 * measured them into the frame-245 burst; see
 * project-sisyphus-s2n.
 *
 * Every address is a field, as everywhere else in this port, so a
 * host fixture can place them in its own image.
 */
#ifndef SISYPHUS_VBLANK_H
#define SISYPHUS_VBLANK_H

#include <stdint.h>

#include "display.h"
#include "slots.h"
#include "sysctl.h"

/* A FORWARD DECLARATION, not an include, for the reason slots.h gives:
 * a pointer parameter needs only the tag. */
struct sis_clock;

/* The per-player record walk both animation publishers share. On
 * the board the records start at $400018 on a 226-byte stride and
 * the count is the word at $400396.
 *
 * Each publisher has its own pair of ROM tables and its own pair of
 * hardware cells; the record's flag byte at +25 picks the second of
 * each pair when it is non-zero. */
#define SIS_ANIM_STRIDE 226u

struct sis_anim {
    uint32_t rec;
    uint32_t nplay;
    uint32_t tab_lo;
    uint32_t tab_hi;
    uint32_t out_lo;
    uint32_t out_hi;
};

/* $26BEE and $26C78, the two per-player animation publishers.
 *
 * They are near-twins, and the five differences are the reason they
 * live side by side here rather than behind one parameterised
 * helper - each one is a place a port can silently agree with the
 * wrong routine:
 *
 *                   $26BEE              $26C78
 *   index byte      record +112         record +113
 *   extra gate      +216 must be 0      none
 *   index shift     asr.l #2 then x2    asr.l #1 then x2
 *   tables          $20B34 / $20B54     $20B74 / $20B94
 *   publishes to    $B00006 / $B0000E   $B00016 / $B0001E
 *   wrap bound      63                  31
 *
 * An index byte of $FF means the slot is inactive and is left
 * alone. Otherwise one word is copied from the table to the cell
 * and the index advances.
 *
 * Two signed reads, both pinned by diff_26bee.rhai:
 *
 * - the index is sign-extended before the shift ($26C26 and
 *   $26CA8 are ext.w then ext.l), so an index with bit 7 set
 *   reads BELOW the table rather than far above it.
 * - the wrap test is a "ble", which is SIGNED, so a negative index
 *   never wraps: $26C78 with index $80 advances to $81 and stays
 *   there.
 *
 * Neither is reachable while the routine's own wrap keeps the index
 * in range, but the port reads them the way the ROM does.
 *
 * The player loop compares for INEQUALITY against the count word,
 * so a count the byte index can never equal does not terminate.
 * That is the ROM's own shape; the count is a small positive
 * number in every state the game reaches. */
void sis_26bee(uint8_t *mem, const struct sis_anim *a);
void sis_26c78(uint8_t *mem, const struct sis_anim *a);

/* $288F8: pick one of three sound ids by a threshold on a timer
 * word and hand it to $158AC.
 *
 *   timer >= 24        -> $67
 *   12 <= timer < 24   -> $65
 *   timer < 12         -> $61
 *
 * The ROM writes these as "moveq #n,d0; cmp.w timer,d0; bgt", so
 * the constant is on the LEFT and the branch is taken when the
 * CONSTANT is greater. Read the other way round the thresholds
 * invert; diff_288f8.rhai carries both boundaries.
 *
 * The comparison is signed. On the board the timer is $4003EA, and
 * $158AC's own suppression word is $4003B8 - the same cell $100E0
 * arms at 300, so a sound asked for during that window is dropped
 * rather than queued. */
struct sis_sndpick {
    uint32_t timer;
    uint32_t snd_dis;
    uint32_t snd_latch;
};

void sis_288f8(const uint8_t *mem, const struct sis_sndpick *s);

/* $2893C: a two-sample input debounce.
 *
 *   state |= (prev & in)     set a bit only when both samples agree
 *   state &= (prev | in)     clear a bit only when both agree
 *   prev   = in
 *   edges |= (state ^ old) & old
 *
 * so a bit moves only when two consecutive reads agree, and every
 * bit that went from set to clear is ORed into the edge byte. The
 * edge byte accumulates; it is never replaced.
 *
 * On the board the port is $F60001 and the three cells are $4003A8,
 * $4003AA and $4003AC. The port does not answer a debug read, so
 * diff_288f8.rhai measures it by staging the folds to collapse. */
/* THE FOUR DEBOUNCE CELLS, constants rather than a context. Both
 * shipped initialisers held the same addresses - board.c spelled them
 * B_INPORT/B_F3A8/B_F3AA/B_F3AC and rom3.c spelled them against the
 * map - which is what a context looks like when every member is a
 * fact about the board. */
#define SIS_IN_PORT SIS_INPORT_ADDR
#define SIS_IN_PREV SIS_INPUTDBNC_ADDR
#define SIS_IN_STATE (SIS_INPUTDBNC_ADDR + 2u)
#define SIS_IN_EDGES (SIS_INPUTDBNC_ADDR + 4u)

void sis_2893c(void);

/* $28C38: a three-level countdown over a record.
 *
 *   +4  a byte, reloaded at 5   six steps
 *   +2  a byte, reloaded at 9   ten steps
 *   +0  a word
 *
 * Six times ten is sixty, so at 60 Hz the word is a one-second
 * clock. $FF at +4 disables the whole thing.
 *
 * Each byte is tested for SIGN after its decrement, not for zero,
 * which is what gives six and ten steps rather than five and nine.
 *
 * Answers a bit mask: 2 when the word moved, and 3 when the word
 * reached -1. $28C68 ORs in bit 0 and then FALLS THROUGH to the
 * bit 1 OR, so -1 always carries both. */
/* THE CLOCK SUB-RECORD, five bytes, which records.h declares with the
 * instruction behind each field. It is not an array entry: the walk
 * reaches one embedded at +$6A of an animation record and $28BF0 ticks
 * a standalone one, so nothing indexes it and it has no stride. */
int32_t sis_28c38(struct sis_clock *r);

/* $26D4E: a two-level counter that pushes onto the $26B66 queue
 * each time it carries.
 *
 * The inner byte counts seven values and the outer six - both wrap
 * tests are "cmpi.b #n" with a signed, inclusive "ble", so the
 * bounds 6 and 5 mean seven and six. Each inner wrap steps the
 * outer and pushes the outer's NEW value plus 12.
 *
 * $26D5A guards on SIGN, not on a sentinel: a negative inner byte
 * returns before anything moves at all.
 *
 * On the board the counters are $400460 and $40045E. */
struct sis_tick {
    uint32_t inner;
    uint32_t outer;
    uint32_t qc;
    uint32_t cap;
};

void sis_26d4e(uint8_t *mem, const struct sis_tick *t);

/* $26D8A: the horizontal scroll.
 *
 * Reads a speed byte, sign-extends and HALVES it with an arithmetic
 * shift, negates it when the direction byte is exactly $FF, adds
 * the result to an accumulator word and publishes the accumulator
 * to the scroll register. It then folds speed * 32 into bits 5..13
 * of up to sixty words on the display page, leaving the $C01F bits
 * of each word untouched.
 *
 * Two details worth keeping:
 *
 * - the page offset is bit 3 of the option word, shifted to $100
 *   and doubled to $200. $26F3E does the same arithmetic on
 *   $4003B0, which is this word with bit 3 FLIPPED, so the two
 *   routines address opposite pages - which is what double
 *   buffering wants.
 * - the walk stops early when the running index equals the word at
 *   the matching position in the terminator list, tested AFTER that
 *   word has been folded. Index i is tested against list[i].
 *
 * On the board: speed $40000A, direction $400004, accumulator
 * $400002, register $820000, option $4003AE, page $A02000 and list
 * $A02180. */
struct sis_scroll {
    uint32_t speed;
    uint32_t dir;
    uint32_t acc;
    uint32_t reg;
    uint32_t opt;
    uint32_t page;
    uint32_t list;
};

void sis_26d8a(uint8_t *mem, const struct sis_scroll *s);

/* $26B88: drain a byte stack, applying one patch record per byte.
 *
 * The stack grows UP from `floor` and `sp` holds a pointer one past
 * the top. Each popped byte indexes `rectab` by four to reach a
 * record; the record's first byte is a word count, its second
 * indexes `dsttab` by four, and the words follow from the record's
 * third byte. Each word is stored through its own destination long:
 *
 *   for i in 0..count:
 *       *(word *)*(long *)(dsttab + listidx * 4 + i * 4) = rec[2 + i]
 *
 * Both loop guards are easy to read backwards and both are pinned
 * by diff_26b88.rhai. $26B92 ends the drain on a ZERO pointer, and
 * $26B9E is cmpa.l followed by "bcc", which is UNSIGNED - the drain
 * ends when the floor is at or above the pointer.
 *
 * Three signed reads: the popped byte is sign-extended before being
 * scaled, the count byte is sign-extended and compared with a
 * signed "bge" - so a count with bit 7 set copies NOTHING - and the
 * list index is sign-extended too. The records the game ships all
 * carry small positive counts.
 *
 * On the board: sp $400408, floor $40040C, rectab $20AE4 and
 * dsttab $20840, whose pointers reach the sprite cells at $B002C2
 * and up. */
struct sis_patch {
    uint32_t sp;
    uint32_t floor;
    uint32_t rectab;
    uint32_t dsttab;
};
/* ^ sis_26b88's old context. Both wirings held the SAME four map
 * cells, so the routine reads them in place and takes nothing, which
 * is the ROM's own signature and what collapsed its shim. */

void sis_26b88(void);

/* $1AC18: the trackball delta reader.
 *
 * For TWO players - a fixed count, not the $400396 word - and two
 * axes each, it reads a raw byte from the trackball port, subtracts
 * the previous raw sample, stores the new sample and stores the
 * delta:
 *
 *   player p, X: port + p*4 + 1, prev +201, delta +199
 *   player p, Y: port + p*4 + 3, prev +200, delta +198
 *
 * The subtraction is a BYTE sub, so it wraps mod 256 and is read
 * back signed - which is what the correction below is for.
 *
 * THE CLAMP INVERTS. When the delta falls outside -96..96 AND its
 * sign differs from the delta stored last time, the counter is
 * taken to have wrapped, so the delta is replaced by the extreme of
 * the OTHER direction: a positive delta becomes -128 and a negative
 * one becomes 127. $1AC64 is "tst.b d2; bge" into the -128 arm, so
 * reading the two branches the other way round is the easy mistake
 * and a silent one. When the signs agree the out-of-range delta is
 * kept as it stands.
 *
 * On the board the records start at $400018 on the usual 226-byte
 * stride and the port is $F20000. The port does not answer a debug
 * read, so diff_1ac18.rhai recovers the live sample from the cell
 * the routine stores it in. */
/* The trackball pair: the records it steps and the port it reads.
 * board.c's B_SLOTS and B_BALLPORT are the same two addresses. */
#define SIS_BALL_REC SIS_SLOTS_ADDR
#define SIS_BALL_PORT SIS_TRACKBALL_ADDR

void sis_1ac18(void);

/* $18DCA: the bouncing object updater.
 *
 * Walks ten-byte records - x, y, dx, dy as words, positions in 16.4
 * fixed point - as many as the BYTE at `count` names. For each:
 *
 *   cx = x + dx,  px = cx >> 4        (asr, so negatives round down)
 *   cy = y + dy,  py = cy >> 4
 *
 *   px < 8   and dx < 0  -> dx = -dx
 *   px > 328 and dx > 0  -> dx = -dx
 *   py < 0   and dy < 0  -> dy = -dy
 *   py > 224 and dy > 0  -> dy = -dy
 *
 *   commit cx and cy only when 8 <= px <= 328 and 0 <= py <= 224
 *
 * THE ORDER MATTERS AND IS EASY TO GET WRONG. The commit test runs
 * after the negations but against the candidate computed from the
 * ORIGINAL velocity, so a frame that bounces does not move at all:
 * the position holds and only the velocity flips. A port that
 * commits first, or recomputes the candidate after negating, walks
 * the object into the wall.
 *
 * Each bounce also requires the velocity to agree in sign with the
 * wall, so an object already heading back in-bounds is left alone
 * even with its candidate outside. That is what stops the bounce
 * firing every frame while the object climbs out.
 *
 * The commit is a single gate over BOTH coordinates, so a bounce on
 * one axis holds the other too.
 *
 * On the board the records are at $400A9C and the count byte is
 * $4003E2 - the same cell $26F3E reads as its nosort flag. Both
 * readings are board-confirmed in their own routine; whether the
 * cell is dual-purpose or one name is loose is not settled, and
 * nothing here depends on settling it. */
/* sis_18dca's two addresses were a context here. Both wirings held the
 * same map cells, so the routine reads them in place and takes nothing
 * - the ROM's own signature, and what collapsed its shim. */
void sis_18dca(void);

/* $28D02: save-and-stamp, or restore, the scroll seam.
 *
 * `mode` is the LOW BYTE of the long argument the ROM reads at
 * sp@(15). Non-zero saves, zero restores.
 *
 * The cursor comes from the vertical scroll word:
 *
 *   a0 = base + ((scroll & $FFF8) * 16)
 *   a1 = a0 + shadow
 *
 * so the low three bits of the scroll are dropped and the seam
 * moves in whole eight-row steps. The x16 is an asl.l #3 followed
 * by an add.l of the value to itself, which reads as x8 at a
 * glance.
 *
 * Sixteen rows follow, four words each and 128 bytes apart - eight
 * bytes go on the words and $28D76 adds the other 120.
 *
 * SAVING ALSO WRITES. The save branch stashes each word and then
 * replaces it, with the row index and that index plus 16, 32 and
 * 48, interleaved one word at a time. A port that treats the save
 * as read-only leaves the seam unstamped.
 *
 * THE TWO CURSORS DO NOT START ALIKE. $28D2E wraps a1 the moment
 * it is built, but a0 has no matching check - only the per-row wrap
 * at $28D94 ever moves it. So a scroll high enough to push a0 past
 * the limit writes row 0 OUTSIDE the window and wraps only from row
 * 1 on. a0 stays in range for any scroll below $200, which is
 * everything the game sets, but the asymmetry is real and
 * diff_28d02.rhai pins it: a port that wraps both cursors up front
 * disagrees with the board.
 *
 * On the board: scroll $400000, base $A00440, shadow $1000, and the
 * window wraps above $A01FFF by $2000. */
struct sis_seam {
    uint32_t scroll;
    uint32_t base;
    uint32_t shadow;
    uint32_t wrap_at;
    uint32_t wrap_by;
};

void sis_28d02(uint8_t *mem, const struct sis_seam *s, uint8_t mode);

/* $28A96: the per-player clock driver.
 *
 * Three passes over the player records, as many as the count word
 * names.
 *
 * PASS 1 ticks each player's clock through $28C38 - the record is
 * the player's own +106 word with its +108 and +110 counters. A
 * mode of 8 at +26 skips the tick but still publishes the slot
 * word. The answer's two bits then drive:
 *
 *   bit 0, the clock hit -1: state +24 := 2, the clock zeroed and
 *     disabled, the animation index +113 := $FF, one word published
 *     by the flag at +25, and a flag raised for pass 2.
 *   bit 1, the clock moved: a clock of exactly 4 CLEARS the index;
 *     a clock ABOVE 5 sets it to $FF and republishes. A clock of 5,
 *     or anything below 4, leaves it alone - $28B18 is a BGE
 *     against 5, so the arm runs only when 5 is not >= the clock.
 *
 * The slot word is published when the mode was 8 or when bit 1 is
 * set, and NOT when a tick moved nothing.
 *
 * PASS 2 runs only if pass 1 expired somebody. It sets the state
 * word to 4 and walks again, acting on players still in state 1
 * whose mode is not 6: a clock already at zero expires them, and a
 * clock below 5 is clamped UP to 5 and republished.
 *
 * PASS 2 USES A STALE POINTER, AND SO DOES THIS PORT. $28A96 never
 * reloads a3 for the second pass. Its $286EE call uses
 * "pea a2@(106)" - the current player - but the three clock writes
 * at $28BA2, $28BA8 and $28BAA go through a3, which pass 1 left
 * pointing at the LAST player's clock. So an early player taking
 * the zero-clock path has its state byte set, because that write
 * uses a2, while the clock that gets zeroed belongs to somebody
 * else and its own is left standing.
 *
 * It is reachable: a mode-8 player is skipped by pass 1 and can
 * arrive at pass 2 in state 1 with a zero clock. diff_28a96.rhai
 * stages exactly that and the board agrees, so this is the ROM's
 * behaviour and not a misreading. `last` below is the stale
 * pointer, deliberately carried across.
 *
 * PASS 3 ticks one more clock: bit 0 disables it, and bit 1
 * publishes when the clock is under 11 and the state word is 2.
 *
 * On the board: records $400018, count $400396, state word
 * $400390, aux clock $40039E, and the two published cells $B00016
 * and $B0001E. */
#define SIS_PCLOCK_LO 0xF00Fu
#define SIS_PCLOCK_HI 0xAF00u

struct sis_pclock {
    uint32_t rec;
    uint32_t nplay;
    uint32_t statew;
    uint32_t aux;
    uint32_t out_lo;
    uint32_t out_hi;
    const struct sis_slotword *sword;
};

void sis_28a96(uint8_t *mem, const struct sis_pclock *p);

/* $28972: the service switch and the start requests.
 *
 * Every bit of the input port is ACTIVE LOW, so a SET bit in the
 * debounced state means that button is RELEASED, and the edge byte
 * records presses. Bit 0 is START1, bit 1 is START2, bit 6 is
 * SERVICE.
 *
 * It debounces first, then handles a start request: an edge, with
 * the state word equal to 1, clears that edge bit and asks
 * bios_startgame. A non-zero answer sets the count and moves the
 * state word to 5. The clear happens BEFORE the call, so a refused
 * request still consumes the press; and the state test comes
 * first, so a request in the wrong state consumes nothing at all.
 * The two blocks re-read the state word, so a successful
 * one-player start makes the two-player block a no-op.
 *
 * Then, only while SERVICE is held:
 *
 *   both starts released -> sis_halt(). That spin does NOT pet the
 *     watchdog, where the freeze below does, so the board resets
 *     into the BIOS self test. It is the mechanism, not a fault.
 *   otherwise -> save and stamp the seam if START1 is held down,
 *     mask, spin petting the watchdog until service releases,
 *     unmask, then add 60 to each active player's clock clamped at
 *     360, restore the seam on the same condition, and set the
 *     flag byte to 64.
 *
 * The clock gate skips a state byte of 0 or 2, and the clamp is a
 * signed ble against 360, so exactly 360 is left alone. The player
 * loop runs TWICE regardless of the count word.
 *
 * On the board: state word $400390, count $400396, records
 * $400018, flag byte $4003B2, watchdog $880000. */
struct sis_svc {
    uint32_t statew;
    uint32_t nplay;
    uint32_t rec;
    uint32_t flagb;
    /* `watchdog` STOOD HERE. $880000 is board-fixed and the map names
     * it SIS_WATCHDOG_ADDR, so sis_watchdog_pet reads it rather than
     * being handed it. */
    const struct bios_state *bios;
    const struct sis_seam *seam;
};

void sis_28972(uint8_t *mem, const struct sis_svc *s);

/* BIOS_VBL_A and BIOS_VBL_B - the two services $28788 calls for
 * effect only - moved to bios.h, which is where bios_stage_blit
 * has to see them in order to perform them on the cartridge. On
 * the host they stay witnessed, as the rule in bios.h has it. */

/* $28788: the VBLANK driver. Everything else in this file hangs
 * off it, once a frame.
 *
 * In order: a latch byte, when set, bumps the frame count, copies
 * the vertical scroll into the horizontal accumulator, takes the
 * flipped page word into the option word and clears itself. The
 * three registers are then published unconditionally. The
 * horizontal scroll runs only when its arm byte is set, its
 * direction byte is at least 2 SIGNED, and its tick byte is
 * exactly 1.
 *
 * Then the chain: the two animation publishers, the queue counter,
 * the patch applier, the two witnessed BIOS calls, the clock
 * driver, the trackball and the service switch. Then the watchdog
 * is petted.
 *
 * THE DEADMAN. $28836 compares the seen byte against the heartbeat.
 * Different: copy one to the other and clear the counter. The
 * same: bump the counter, and once it passes 20 call sis_deadman,
 * which spins with nothing petting the watchdog so the board
 * reboots. The test is a signed ble, so exactly 20 is still safe.
 * This is a deadman, not a fault: the heartbeat is somebody else's
 * to move.
 *
 * Then the attract poller, and a sound arm that is skipped when
 * its word is -1. Otherwise bios_budget answers, a zero answer
 * clears a flag byte, and then the SAME comparison is made twice
 * with opposite branches - $2887E sends "answer >= word" on and
 * $28886 sends "answer <= word" to the exit - so only a strictly
 * greater answer requests sound $41, a strictly lower one just
 * stores, and equal does neither.
 *
 * Finally the display gate: a clear build byte skips both the
 * option republish and the build itself.
 *
 * On the board the cells are the $4003xx and $4000xx ones named
 * against each field. */
struct sis_vblank {
    uint32_t latch;
    uint32_t frames;
    uint32_t vscroll;
    uint32_t hscroll;
    uint32_t opt;
    uint32_t flip;
    uint32_t reg_h;
    uint32_t reg_v;
    uint32_t reg_opt;
    /* `watchdog` went the same way: see the note above. */
    uint32_t sndw;
    uint32_t sndflag;
    uint32_t heart;
    uint32_t seen;
    uint32_t dead;
    uint32_t build;
    uint32_t statew;
    uint32_t w392;
    uint32_t w75a;
    uint32_t scr_arm;
    uint32_t scr_dir;
    uint32_t scr_tick;
    uint32_t snd_dis;
    uint32_t snd_latch;

    const struct sis_scroll *scroll;
    const struct sis_anim *anim_a;
    const struct sis_anim *anim_b;
    const struct sis_tick *tick;
    /* `patch` went with sis_26b88's context: it reads its four cells
     * out of the map, so there is nothing to hand it. */
    const struct sis_pclock *pclock;
    const struct sis_svc *svc;
    const struct sis_boot *boot;
    /* `bobj` went with sis_18dca's context. */
    const struct sis_sndpick *sndpick;
    const struct bios_state *bios;
    struct bios_blit *vstage;

    /* the display build, whose own entry takes its arguments
     * rather than reading them */
    const struct sis_btables *bt;
    const struct sis_ext_tables *xt;
    struct sis_bpage *pg;
    uint8_t *list;
    uint16_t *count;
};

void sis_28788(uint8_t *mem, const struct sis_vblank *v);

/* $10116: the VBLANK slot, reached from the jump table at $10006.
 *
 * Acknowledges the video interrupt, bumps two BYTE counters, runs
 * $28788, and keeps the lowest stack pointer ever seen.
 *
 * The ROM's own entry and exit - the register save and the rte -
 * belong to crt0, not here: this is the body between them. The
 * stack mark goes through sis_stack_mark for the same reason.
 *
 * On the board: acknowledge $8A0000, counters $400016 and
 * $400014, mark $400440. */
struct sis_vbl_entry {
    uint32_t ack;
    uint32_t c16;
    uint32_t c14;
    uint32_t spmark;
    const struct sis_vblank *v;
};

void sis_10116(uint8_t *mem, const struct sis_vbl_entry *e);

/* The tilt accumulator (FUN_00028468): clamp the two tilt
 * words, read the inputs, turn the two trackball deltas into a
 * pair of diagonal deltas, snap that pair to one axis when
 * either side dominates, add them, wrap each word at $18, and
 * answer a flag word.
 *
 * THE DELTAS ARE ROTATED, NOT COPIED. With `da` as a and `db`
 * as b, `w0` moves by -(a+b) and `w1` by (a-b), both in BYTE
 * arithmetic, so each word carries one diagonal rather than one
 * trackball axis.
 *
 * THE SNAP IS A DOUBLING TEST: when one side's magnitude is
 * more than twice the other's the SMALLER side is zeroed, and
 * the comparisons are unsigned on bytes.
 *
 * THE CLAMP AND THE WRAP BOTH FIRE, in that order and once
 * each: a word staged at $100 is clamped to $40 and then
 * wrapped down by $18 to $28 in the same call. Neither is a
 * loop, so a word far out of range comes back still out of it.
 *
 * THE FLAG WORD IS CLEARED, NEVER SET. It starts $F003; bits 0
 * and 1 follow `fold`'s low two bits, bits 15 and 14 `w1`'s
 * wrap up and down, and bits 12 and 13 `w0`'s. */
/* $28468's own five cells. With the debounce and trackball pairs
 * named above there is nothing left to hand it, so rom3_28468 is a
 * bare jmp - the same end sis_180be reached when rom3_effort went. */
#define SIS_TILT_W0 (SIS_DISPBLOCK_ADDR + 0x3Au)   /* $4006A4 */
#define SIS_TILT_W1 (SIS_DISPBLOCK_ADDR + 0x3Cu)   /* $4006A6 */
#define SIS_TILT_DB SIS_EFFORTPAIR_ADDR            /* $4006A8 */
#define SIS_TILT_DA (SIS_EFFORTPAIR_ADDR + 2u)     /* $4006AA */
#define SIS_TILT_FOLD (SIS_INPUTDBNC_ADDR + 2u)    /* $4003AA */

int32_t sis_28468(void);

#endif /* SISYPHUS_VBLANK_H */
