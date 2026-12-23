/* Sisyphus drive-record spawners: plant, match and unplant.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE SCRIPT LIFECYCLE, pulled out of src/slots.c. Four routines that
 * between them arm a drive record with a program, ask whether one is
 * already armed with it, and clear it again:
 *
 *   sis_recctl          $12F44  set or clear a record's script fields
 *   sis_ptrmatch        $12DAE  is any live record running this program
 *   sis_plantrec        $12D46  plant one record from a free table
 *   sis_transplant_from $12DFA  plant from a level's spawn list
 *
 * WHY A MODULE AND NOT src/script.c. The interpreter at $12F8E runs a
 * planted program; these decide which records get one. Keeping them
 * apart leaves script.c as the interpreter and gives the three sibling
 * spawners - sis_marbplace, sis_foeplace and $17346, still in slots.c -
 * somewhere to land. slots.c is 5,700 lines and a bucket; this is the
 * first piece taken out of it rather than the last.
 *
 * WHAT STAYED BEHIND. sis_freescan is in slots.h: six routines there
 * call it and moving it would drag them along. These four reach it the
 * same way any other caller does.
 *
 * THIS HEADER MAY INCLUDE scriptdata.h, which slots.h cannot: pulling
 * it in there drags membus.h behind it and test_vblank.c defines its
 * own rd_w and wr_w. Nothing on that include chain reaches this file,
 * so the sub-table width is the real SIS_SCRIPT_SUBTAB_LEN here rather
 * than a literal 4 tied to it by an assert.
 *
 * WHICH OF THESE CASTS SURVIVE A FULL PORT, since they are not all the
 * same kind of debt:
 *
 *   (int)(int8_t)sub      GOES. It models the ROM's CALL BOUNDARY -
 *                         $12F48 reads the sub-op as a byte and sign
 *                         extends it. When no Atari code calls $12F44
 *                         the sub-op stops being a byte at all and this
 *                         becomes two functions, plant and unplant.
 *   SIS_OFF, sis_ptr      LATER. These are the ROM's RECORD LAYOUT, not
 *                         its code: script_src is four bytes because
 *                         sizeof(struct sis_drive_rec) == $56 is
 *                         asserted. They go when the records stop being
 *                         Atari's bytes, which is a wider change.
 *   (const void *) hops   STAY. That is -Wcast-align, ours either way.
 *
 * The first is gated on the same thing as project-sisyphus-wcgl: nothing
 * of Atari's reading what we write.
 */
#ifndef SIS_SPAWN_H
#define SIS_SPAWN_H

#include <stdint.h>

/* struct sis_script_entry, SIS_SCRIPT_SUBTAB_LEN and SIS_SCRIPT_LEVELS. */
#include "scriptdata.h"

struct sis_drive_rec;

/* Record control (FUN_00012F44): sub 0 arms a record with a program and
 * wakes it, sub 1 unplants it and tears down what it had claimed. A
 * negative sub-op returns at once, which is the ROM's own guard.
 *
 * THE SCRIPT IS A POINTER, and the record keeps it as a sis_ptr: the
 * record's layout is Atari's and sizeof is asserted, so SIS_OFF does the
 * one conversion at the store. On the cartridge that is not a conversion
 * at all. A null script stores zero rather than SIS_OFF(NULL), which on a
 * host would subtract sis_host_image from nothing.
 *
 * VOID, because the D0 residue is dead at every caller. */
void sis_recctl(struct sis_drive_rec *rec, int32_t sub,
                const uint16_t *script);

/* Pointer matcher (FUN_00012DAE): 1 when a live drive record is already
 * running `script`, 0 otherwise. Walks all 25 records.
 *
 * IT TAKES THE SCRIPT, NOT THE ENTRY THAT HOLDS ONE. The ROM is handed a
 * spawn list entry and digs the pointer out; every caller here has the
 * pointer already, and the entry has its own type.
 *
 * NULL IS A VALUE, not an error: an entry with no script is the one that
 * takes $12DFA's random arm, and a live record holding flavor $0C counts
 * as already holding it. Tested before SIS_OFF for the null reason
 * above. */
int32_t sis_ptrmatch(const uint16_t *script);

/* Record planter (FUN_00012D46): take the first free record from the
 * table, or do nothing when none is clear; plant it through sub 0 with
 * the caller's program. Every address is absolute. */
struct sis_plantrec {
    /* THE SCRIPT IS A POINTER, as sis_recctl takes one. Each wiring
     * still supplies Atari's own copy through SIS_AT: in the substituted
     * build the ROM's tables hold $1D854 and sis_ptrmatch compares
     * script_src against them, so planting our copy's address instead
     * would make the matcher miss and plant twice. The generated
     * sis_script_plant is what a full cartridge wants; switching to it
     * is project-sisyphus-wcgl.
     *
     * THIS WAS BRIEFLY A uint32_t, to satisfy clang-tidy. That was
     * backwards: the tidy leg was linting board.c and rom3.c with host
     * flags, where SIS_AT expands to `sis_host_image + a` and cannot sit
     * in a static initializer, and NEITHER FILE IS EVER COMPILED FOR A
     * HOST. The Makefile lints the board-only sources natively now. */
    const uint16_t *script;
    uint32_t ftab_addr;
    /* req, cnt, q and t1 were fields here, copied into a struct for
     * sis_recctl at every call. That routine reads all four out of the
     * map now, which is what collapsed its shim. */
};

void sis_plantrec(const struct sis_plantrec *t);

/* Transition planter (FUN_00012DFA): for each entry in the level's spawn
 * list whose trigger span the marble pair straddles and which nothing is
 * already running, plant a drive record; then sweep the records the
 * marble has left behind.
 *
 * THE CLASS PAIR IS AN ARGUMENT, as it is for sis_marbplace and
 * sis_foeplace: $12DFE and $12E02 take it off the stack.
 *
 * THE TABLES ARE ARGUMENTS TOO, and there is no form without them. A
 * two-argument wrapper that supplied the generated tables was wrong for
 * the substituted build, whose spawn lists still name the ROM's own; the
 * caller picks, because only the caller knows which data is in play.
 * rom3_12dfa casts the ROM's directory in place, board.c wires the
 * generated tables, and a fixture passes what it staged.
 *
 * `levels` is six lists, indexed by the level word. $12E0E spells that
 * index as `$1DEC0 + level * 4` and reads a long, which is what a
 * compiler emits for an array of pointers: the multiply is the stride
 * and the read is the dereference. A FIXTURE PASSES ITS OWN, which is
 * the point of the seam: the vectors used to build these by writing
 * big-endian longs over $1DEC0 in the staged image, and can declare
 * them now.
 *
 * `subs` is the four-by-four at $1DED8 that a null script draws from. */
void sis_transplant_from(int c1, int c2,
                         const struct sis_script_entry *const *levels,
                         const uint16_t *const (*subs)[SIS_SCRIPT_SUBTAB_LEN]);

#endif /* SIS_SPAWN_H */
