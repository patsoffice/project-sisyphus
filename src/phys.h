/* Sisyphus marble physics and scroll core.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * Ports of the position publish (1BAB2), quantize (1BB50),
 * ground query (1CC62), height walker (1CABA), direction init
 * (25B40), and scroll tracker (1B9CC). Slot records are raw
 * bytes with explicit big-endian fields, mirroring the ROM
 * layout exactly on both targets.
 */
#ifndef SISYPHUS_PHYS_H
#define SISYPHUS_PHYS_H

#include <stddef.h>
#include <stdint.h>

/* A FORWARD DECLARATION, not an include, for the same reason slots.h
 * gives: pulling records.h in drags membus.h with it and test_vblank.c
 * defines its own rd_w and wr_w. A pointer parameter needs only the
 * tag. */
struct sis_player_rec;
/* THE TAGS sis_sight AND sis_gate TAKE. The head is every record's
 * prefix and the type-$0F record is the one $264AA takes in A1; the
 * other three kinds arrive as a head and are cast under `kind`. */
struct sis_rec_head;
struct sis_f0f_rec;

/* `struct sis_pstate` AND `struct sis_wtables` STOOD HERE and both went
 * with the four ports that were their only reason to exist. Between
 * them they held a position, a tile pair, a slope, a sixteen-word
 * height cache, eleven table bases and a bound - the entire working set
 * of $1BB50, $1BAB2, $1CABA and $1CC62, as a caller's object. The ROM
 * keeps all of it in the display block at $40066A and in sis_cells, and
 * the surviving ports read it there.
 *
 * THE `bound` NOTE THAT STOOD HERE WAS THE WARNING, written when this
 * struct was audited and deliberately left alone: three fixtures
 * spelled one ROM quantity three ways - test_phys passed 40 DECIMAL,
 * test_setup 0, the sight fixtures $40 - "each self-consistent against
 * its own staged terrain, so none is wrong, but one ROM quantity is
 * spelled three ways." It also recorded why deriving it was hard: it
 * wants the level pointer, and $17806 is the wrong guard. sis_rcaba
 * needed neither answer. It reads `at_u32(SIS_LVLREC_ADDR)` and takes
 * the word at +$18, which is what the ROM does, and the three spellings
 * stop existing rather than get reconciled. */

/* `sis_quantize`, `sis_walk`, `sis_publish` AND `sis_ground` STOOD HERE.
 * $1BB50, $1CABA, $1BAB2 and $1CC62 are sis_pubsplit in slots.h and
 * sis_rcaba, sis_rbab2 and sis_rground in respawn.h - substituted, and
 * reading the cells the ROM reads. These four were a second port of the
 * same chain onto `struct sis_pstate`, which is a private address
 * space. src/phys.c has the citations. */
/* THE EIGHT DIRECTION VECTORS, and the record is a player's: this
 * seeds rose_x, rose_y and rose_z and clears rose_sel, all of which
 * live past +$74 and so exist only in sis_player_rec. It already
 * reached them through SIS_PLAYER_AT, which named the offsets without
 * naming the type - the halfway state $160F6 was in. */
void sis_windrose(struct sis_player_rec *slot, const int8_t *d4,
                  const int8_t *d5);

/* THE ONE SIGHT OBJECT, defined in src/phys.c beside the sis_gate that
 * takes it. It was in src/board.c, which does not compile for a host,
 * so no host test could reach it and each kept a mutable copy; see the
 * note on the definition. It is a context of addresses rather than
 * anything Atari passed, and it goes when sis_gate reads $264AA's
 * tables as typed globals the way $1281C does. */
extern const struct sis_sight sis_board_sight;
/* `sis_scroll` STOOD HERE. $1B9CC is sis_rscroll in respawn.h, and that
 * one is substituted; this was a second port of it that read the class
 * byte at +$16, inside `ground`, where the ROM reads it at +$58.
 * src/phys.c has the citations. */

/* ONE ENTRY OF A ROW'S EXTENT LIST, and the reason this type exists is
 * that the ROM holds an ARRAY of them. $26800 onward walks it with
 * `addq.l #$A` and reads five words off the cursor, which is a struct
 * someone declared in 1985 and an assembler laid down in ROM; the port
 * was spelling it `p + 2`, `p + 4`, `p + 6`, `p + 8` and stepping by a
 * literal ten.
 *
 * Terminated by a `col` of $FFFF rather than counted. The walk compares
 * the probed column against `col`, gives up once it is below
 * `col - span`, and otherwise reads the other three. */
struct sis_extent {
    uint8_t col[2];    /* +0  the column this extent ends at */
    uint8_t span[2];   /* +2  how far back from col it reaches */
    uint8_t kind[2];   /* +4  0..7 emits; 8 and $FFFE take their own
                        *     arms; anything else falls back */
    uint8_t rise[2];   /* +6  added to the record's height word */
    uint8_t shape[2];  /* +8  the word an emit writes as the triple's
                        *     value, and what the $FFFE arm tests
                        *     against the record's ground */
};

/* THE FOUR ROM TABLES $264AA READS, each an immediate in the routine.
 * The members are named for what they hold - these were ea2a, eaca,
 * ead2, eaf4, eaba, eabf and eac4, which named only their own
 * addresses and hid that THREE OF THEM WERE ONE TABLE: $26666 loads
 * $1EABA, $2667A adds $A and $26692 adds 5, so $1EABF and $1EAC4 are
 * not addresses the ROM holds at all. */
struct sis_sight {
    /* NO `mem`. Every address below is absolute and the routine reads
     * it through SIS_AT, the way $264AA's own immediates do. */
    /* A POINTER PER ROW to that row's struct sis_extent array. */
    uint32_t rowdir;
    /* THREE FIVE-BYTE RUNS of signed per-row column steps, picked by
     * diagonal and then parity. A scan of five rows takes a sixth
     * entry and reads across into the next run, which is why this is
     * one table and not `int8_t [3][5]`. */
    uint32_t steps;
    /* EIGHT MASKS, ff fe fc f8 f0 e0 c0 80, indexed by the low three
     * bits of a column. */
    uint32_t cornermask;
    /* SEVENTEEN WORDS EACH AND PARALLEL, both indexed by the height
     * delta between the two probes: the shape word to emit and the
     * rise to emit it at. */
    uint32_t shape;
    uint32_t rise;
};

/* The spacing between `steps` runs - $26692's addq and $2667A's $A. */
#define SIS_SIGHT_STEP_RUN 5u

/* THE FIVE ADDRESSES THEMSELVES, named once. Every one is an immediate
 * in $264AA and every one is REAL DATA IN OUR IMAGE: tools/extents.py
 * cuts $1D35F-$251DD out of the Atari ROM verbatim and sys1.ld places
 * it where the ROM had it, so all five land at their own addresses.
 * Nothing has to invent a table here, and a fixture that points
 * somewhere else is testing data it wrote itself. */
#define SIS_SIGHT_ROWDIR 0x1EA2Au     /* $2676C */
#define SIS_SIGHT_STEPS 0x1EABAu      /* $26666 */
#define SIS_SIGHT_CORNERMASK 0x1EACAu /* $26892 */
#define SIS_SIGHT_SHAPE 0x1EAD2u      /* $26A2C */
#define SIS_SIGHT_RISE 0x1EAF4u       /* $26A58 */

/* THIS STRUCT HAS LOST FOURTEEN FIELDS AND IS STILL THE SAME MISTAKE.
 *
 * EIGHT WENT WITH sis_height, every one read by that routine and by
 * nothing else: hed0a, heb3a, hed36, hed62, h417e, h4182, h4176 and
 * s98a. sis_177f8 reads all of their addresses out of the map, which
 * also retired boardsight.c's three self-flagged values, `s98a` among
 * them ("UNCONFIRMED: ROM reads ($40098A); unread here"). `lvlscroll`
 * went with no reader at all, and the `bound` note went with
 * sis_height's guard - it is the word at lvl + $18, which sis_177f8
 * reaches through $400474 the way $17806 does.
 *
 * SIX MORE WENT WITH sis_walk, now retired: `tiles`, `terrain`,
 * `chain`, `wbase` and `sums` were that routine's tile lookup for the
 * ground cache, and `ea6a` was already marked "never read by the
 * port". sis_sight never touched any of them.
 *
 * AND FOUR WERE CELLS THE ROM READS LIVE, every one wired to 0 by
 * boardsight.c because its writer was declined: `scroll` is $40097E,
 * `opt394` the level word at $400394, and `lvl` and `var45c` the two
 * halves of the row table's address, ($400474) and $40045C. `scroll`
 * at zero is what stopped the Marble Munchers drawing. src/phys.c
 * carries the instruction for each.
 *
 * WHAT IS LEFT IS SIX ROM TABLE ADDRESSES, every one an immediate
 * in the routine that reads it. They are still threaded rather
 * than read from the map, which is the same shape as the fields
 * above and the obvious next thing to retire. */

/* `struct sis_sstate` STOOD HERE. It held the $40074E build cursor and
 * the $400988 parity bit as a CALLER'S OBJECT, which the ROM has no
 * equivalent of - $264BA and $264C0 reach both cells directly - and
 * neither half survived contact: `cur` was never read by anything, and
 * no caller needs to carry the parity because both sides recompute it
 * per row before any use. sis_sight keeps a local and writes both
 * cells through; src/phys.c has the citations. */

/* $177F8, the height query, DECLARED HERE AND DEFINED IN src/slots.c -
 * the body is placed there for its section, the subject belongs to
 * this header. One declaration, because slots.h carried a second copy
 * and this file carried a second PORT: `sis_height` stood here and is
 * retired, with src/phys.c holding the three differences the ROM
 * settled. slots.h includes this one, so the body still sees it. */
int16_t sis_177f8(int32_t lane, int32_t row, int32_t dir);

/* The sight builder (FUN_000264AA): walk the rows a record can see
 * and emit a triple - value, row, height - per hit, through a cursor
 * it keeps in $40074E.
 *
 * THE TAG IS THE POINT OF THIS COMMENT. This port carried no subject
 * at all, so coverage.py counted $264AA among the three cartridge
 * routines with no C and listed sis_sight in its UNTAGGED_OK ratchet.
 * Every tool that reads the port therefore reported a routine as
 * missing while its port sat here fully wired, down to the seven
 * tables BOARD_SIGHT fills. That is exactly the hole the head of
 * coverage.py describes sis_extents falling into.
 *
 * `kind` PICKS THE CURSOR AND THE COUNT, which is the whole of the
 * ROM's three-way entry: below 2 it builds at slot+$38 for five rows,
 * at 2 it builds at slot+$2C for five, and above 2 at rec+$26 for
 * three. The ROM takes that third record IN A1 rather than on the
 * stack, which is why `rec` is a parameter here and why no
 * stack-argument shim could ever substitute the kind-3 entry -
 * $19E42's path - without reading a register C cannot name.
 *
 * THE ROM'S TWO PIECES OF LOOP STATE ARE RAM CELLS, not arguments:
 * the $40074E build cursor it advances three words at a time, and the
 * $400988 parity bit it recomputes per row and hands to sis_height.
 * This routine writes both and takes neither. */
void sis_sight(struct sis_rec_head *hd, int kind,
               struct sis_f0f_rec *f0f, const struct sis_sight *t);
/* The shadow gate (FUN_0001281C): clear the slot's +$1C, and if its
 * +$20 word falls inside a lopsided window set +$1C back to 1 and hand
 * the slot to the sight builder with an INVERTED player flag - 1 for a
 * slot that is NOT one of the two players.
 *
 * THE WINDOW IS OFF BY ONE AT BOTH ENDS from the obvious reading: the
 * word must be GREATER than -$10 and LESS than $100, so -$10 is out
 * and -$F is in, $FF is in and $100 is out. diff_1281c.rhai sits on
 * all four edges, because a port with >= or <= anywhere here still
 * looks right in the middle.
 *
 * THIS ROUTINE WAS PORTED TWICE and the other one has been retired.
 * sis_1281c in slots.c did the same four lines but RECORDED the
 * builder call into a struct sis_264aa_call witness instead of making
 * it, because $264AA was believed unported - it is sis_sight, two
 * declarations above. Neither port carried a tag, and sis_1281c
 * claimed the routine through its NAME while sis_gate sat in
 * coverage.py's UNTAGGED_OK, so the duplicate check had only one
 * claimant to see and never fired. That is the hole described at the
 * head of coverage.py, for the third time in one day. */
void sis_gate(struct sis_rec_head *hd, int primary,
              const struct sis_sight *t);

/* Marble orientation from velocity (FUN_0001C014): the slot's two
 * velocity longs at +0x00 and +0x04, shifted down by four, give a
 * direction whose tilt comes off the $1EDA2 two-word lerp, and the
 * descriptor tail writes the result back. A slot in state 0x0A
 * contributes no velocity, and a still marble takes the 0x10/0x10
 * diagonal only in state 4.
 *
 * Its address was recorded nowhere but a field comment in slots.h,
 * which is why tools/callmap.py could not attribute it. */
/* Rebuild a slot's orientation basis from its velocity, then
 * rewrite its eight direction descriptors and four triplets.
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN SIGNATURE and the whole
 * reason rom3_1c014 is a single `jmp`. There was a context of
 * six - a `mem` base, the sine table $1EDA2, the orientation
 * table $24ADE, the bias bytes $24B2C, the interpolation table
 * $1EE6E and the level word - and the shim BUILT ALL SIX INTO
 * BSS AT EVERY CALL, for a measured 297 cycles of wrapper. The
 * four tables are map cells read through the at_ accessors now
 * and the level word is read at $400394 where the ROM reads it.
 *
 * The slot stays a POINTER: the ROM passes one long, a pointer
 * is that long on this target, so the signatures already agree. */
void sis_orient(struct sis_player_rec *slot);

#endif
