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

struct sis_pstate {
    int16_t x;
    int16_t y;
    int16_t z;
    uint16_t fx;
    uint16_t fy;
    int16_t tx;
    int16_t ty;
    int slope;
    int16_t cache[16];
    int16_t g4;
    int16_t g6;
};

struct sis_wtables {
    const uint8_t *mem;
    uint32_t wbase;
    uint32_t stepA;
    uint32_t stepB;
    uint32_t ed0a;
    uint32_t eb3a;
    uint32_t ed36;
    uint32_t ed62;
    uint32_t tiles;
    uint32_t terrain;
    uint32_t chain;
    /* THE SAME QUANTITY sis_sight derives from lvl + $18, carried
     * here as a field because this struct has no level pointer to
     * read it through. diff_17934's header says as much: with
     * $400474 at 0 "the extent bound comes from the reset vector
     * area", which is that dereference of nothing.
     *
     * Audited and deliberately left alone. No board builds a
     * sis_wtables, so unlike the sight field this one has never
     * held a board value, bogus or otherwise - the fixtures are
     * its only callers, and they disagree: test_phys passes 40
     * DECIMAL, test_setup passes 0, and the sight fixtures used
     * $40. Each is self-consistent against its own staged terrain,
     * so none is wrong, but one ROM quantity is spelled three
     * ways.
     *
     * Deriving it would mean adding the level pointer here, and
     * that wants the walker's own guard located first. It is not
     * $17806: that is the whole cartridge's ONLY `cmpw %aN@(24)`,
     * it sits in FUN_000177F8, and the only callers of $177F8 are
     * $26932 and $26996 - not the walker's tree. A four-iteration
     * loop would hoist the bound into a register, which is why an
     * operand search cannot find it. */
    int16_t bound;
    const int16_t *sums;
};

void sis_quantize(struct sis_pstate *st);
void sis_walk(struct sis_pstate *st, const struct sis_wtables *t);
int sis_publish(const struct sis_rec_head *hd,
                struct sis_pstate *st,
                const struct sis_wtables *t);
int32_t sis_ground(struct sis_pstate *st, int rebuild,
                   const struct sis_wtables *t);
/* THE EIGHT DIRECTION VECTORS, and the record is a player's: this
 * seeds rose_x, rose_y and rose_z and clears rose_sel, all of which
 * live past +$74 and so exist only in sis_player_rec. It already
 * reached them through SIS_PLAYER_AT, which named the offsets without
 * naming the type - the halfway state $160F6 was in. */
void sis_windrose(struct sis_player_rec *slot, const int8_t *d4,
                  const int8_t *d5);
void sis_scroll(uint8_t *slot, int flag, struct sis_pstate *st,
                int16_t ref, const struct sis_wtables *t);

struct sis_sight {
    const uint8_t *mem;
    uint32_t ea2a;
    uint32_t ea6a;
    uint32_t eaca;
    uint32_t ead2;
    uint32_t eaf4;
    uint32_t eaba;
    uint32_t eabf;
    uint32_t eac4;
    uint32_t lvl;
    uint32_t var45c;
    /* EIGHT FIELDS WENT WITH sis_height, every one of them read by that
     * routine and by nothing else: hed0a, heb3a, hed36, hed62, h417e,
     * h4182, h4176 and s98a. sis_177f8 reads all of their addresses out
     * of the map, so the board has nothing left to supply here - which
     * also retires boardsight.c's three self-flagged values, `s98a`
     * among them ("UNCONFIRMED: ROM reads ($40098A); unread here").
     *
     * `lvlscroll` went too, with no reader at all. The `bound` note
     * that stood here went with sis_height's guard: it is the word at
     * lvl + $18 and sis_177f8 reaches it through $400474, the way
     * $17806 does.
     *
     * WHAT IS LEFT IS sis_walk's AND sis_sight's. The four below are
     * the tile lookup sis_walk does for the GROUND cache, which is its
     * own routine and not a third copy of $177F8 - it builds four rows
     * of four corners where the height query answers one point. */
    uint32_t tiles;
    uint32_t terrain;
    uint32_t chain;
    uint32_t wbase;
    int16_t scroll;
    int opt394;
    const int16_t *sums;
};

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
