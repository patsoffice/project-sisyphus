/* Sisyphus work-RAM record: the game's fixed cells, as symbols.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A cell whose address travels in a context field costs an address
 * load at every use - eight bytes for a byte clear where the ROM
 * writes `clr.b $400008` in six - and ties up a register across
 * calls, which a call then clobbers. Naming the cell instead lets
 * the compiler emit the same absolute addressing the ROM uses.
 *
 * WHERE THE ADDRESS COMES FROM depends on the target, and that is
 * the point:
 *
 *   - the cartridge: sys1.ld assigns each run an absolute address,
 *     allocating nothing, exactly as it does for _stack_top;
 *   - a host test: src/ramcells.c defines the same arrays as real
 *     objects, so the record relocates by being linked elsewhere
 *     rather than by a fixture restating an address per cell.
 *
 * BYTE ARRAYS, NOT uint16_t. This ROM aliases words and their bytes
 * - $28DC0 reads $400391 as the low half of the word at $400390 -
 * and a native 16-bit object would order those bytes the host's way,
 * not the board's. Reaching the run through the big-endian accessors
 * in membus.h keeps one byte order on both targets; at -Os they fold
 * to a single move anyway.
 *
 * A RUN, NOT A CELL. Adjacent cells share one symbol and are reached
 * by constant index, so the record says what the board's layout
 * actually is instead of leaving it implicit in a set of unrelated
 * addresses that a fixture could contradict.
 */
#ifndef SISYPHUS_RAMCELLS_H
#define SISYPHUS_RAMCELLS_H

#include <stdint.h>

/* $400006, $400008 - the byte $1101E's state 4 saves - and $40000A,
 * at 0, 2 and 4. */
extern uint8_t sis_ram_006[6];

/* NEXT, AND WHY IT IS NOT HERE YET. $4003E2's run - $4003E4,
 * $4003E8, $4003EA, $4003EE and $4003F0 - is reached by six
 * contexts, sis_10fce's `heart` and sis_1464a's `e2` and `count`
 * among them. A cell cannot be half migrated: on a board both
 * spellings resolve to one address, but on a host one is an array
 * and the other a cell inside `mem`, so they would silently
 * disagree. THE MIGRATION UNIT IS A CELL AND EVERY CONTEXT THAT
 * TOUCHES IT, which is why $400006 came first - it had two owners,
 * both in machine.c.
 *
 * Size is not the reason to do this and was measured, not assumed:
 * absolute addressing costs six bytes an access against four off a
 * base already in a register, so a run touched three times in one
 * call-free stretch is cheaper as a field, and $400006's three
 * adjacent clears cost four bytes MORE as symbols. The reason is
 * that the linker then owns the layout and the cells can be moved. */

#endif /* SISYPHUS_RAMCELLS_H */
