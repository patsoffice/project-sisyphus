/* THE SLAPSTIC WINDOW HELPERS, $2FFB8, $2FF28 and $2FF40.
 *
 * THEIR OWN FILE, AND NOT src/sysctl.c WHERE $2BC5C LIVES. Appending
 * them there recompiled that unit and the boot took an address error
 * at frame 326, inside sis_tsearch, with every caller byte-identical
 * to the build before: it is the hazard sis_irq_mask's `noinline` note
 * in sysctl.c describes, reached from the other side. Splitting the
 * unit is the remedy that file's own note points at, so they live
 * here. Keep them here.
 *
 * WHAT THESE THREE ARE is a command to a PAL with no data pins: the
 * ADDRESS is the event and every value read back is noise. See the
 * cells sis_slap_window, sis_slap_table, sis_slap_src and sis_slap_sel
 * in tools/memmap.py for which address means what. */
#ifndef SIS_SLAPSTIC_H
#define SIS_SLAPSTIC_H

#include <stdint.h>

/* $2FFB8: touch the window, then read the bank table's word at 32
 * times the argument, with the caller's status register saved across
 * the pair - where its neighbor sis_bank_select ends on a flat
 * `move.w #$2000,sr` and hands every caller level 0.
 *
 * IT ANSWERS IN D0 AND THE ANSWER CANNOT BE PORTED IN C: see the note
 * on its definition. It is written as the ROM's eight instructions. */
void sis_bank_read(int32_t n);

/* $2FF28 and $2FF40: copy sis_slap_src's word into sis_slap_sel, which
 * is a write INTO the window and so another command. $2FF40 indexes
 * the destination by twice its argument; $2FF28 is the same routine
 * with the index left out. Neither value is read by anything. */
void sis_bank_write(int32_t n);

/* $2FF40: the same copy with the index. On the board it is Atari's own
 * nine instructions as inline assembly, which is the only reading of
 * them that survives: the chip decodes the addresses our code is
 * FETCHED FROM as well as the ones it reads, so a C port is free to
 * move an access to an instruction boundary the matchers can see, and
 * one did. It is a FRAGMENT: it needs the chip already armed and leaves
 * its bank pending, so a caller must own the arm and the commit around
 * it, as $2BC5C does. From an unarmed chip it does nothing, which is
 * what Atari's copy does there too - sis_paint_rows reaches it once a
 * round with the chip idle.
 *
 * ITS OWN FETCHES ARE PART OF WHAT IT DOES, and at Atari's address one
 * of them is load-bearing: slapstic-trace shows 2FF54@2FF5A taking the
 * chip active -> alt-valid, which is the prefetch of this routine's own
 * penultimate instruction arming it. The `move.w (A1),(A2)` reaches the
 * same matcher through A1, so the prefetch is a coincidence of
 * placement that gets there first rather than the mechanism. Which of
 * those two it is decides whether the routine can be moved, and that is
 * settled by trace and not by reading. */
void sis_bank_write_at(int32_t n);

#endif /* SIS_SLAPSTIC_H */
