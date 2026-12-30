/* Machine control: one implementation for the cartridge, one for
 * the host. See sysctl.h for why these four are not ordinary C. */
#include "sysctl.h"

#include "membus.h"
#include "memmap.h"
#include "slapstic.h"  /* sis_bank_write_at, $2BC5C's one callee */

/* NO `mem` AND NO ADDRESS. $28A24 is `clr.w $880000`, a board-fixed
 * cell, so neither the image base nor the address was ever a caller's
 * to choose. SIS_WATCHDOG_ADDR is the map's name for it - the head of
 * tools/memmap.py has cited this cell as the archetypal HARD entry all
 * along, and it was the one HARD cell with no entry of its own. */
void sis_watchdog_pet(void)
{
#ifndef __m68k__
    sis_watchdog_pets++;
    if (sis_watchdog_hook != 0) {
        sis_watchdog_hook();
        return;
    }
#endif
    /* Any write clears it; the value does not matter. */
    at_put16(SIS_WATCHDOG_ADDR, 0);
}

/* The shared half: given a pointer value, keep it when it is
 * below what the cell holds. $10138 is a BPL, so equal does not
 * store. */
static void stack_mark_with(uint32_t cell, uint32_t sp)
{
    if ((int32_t)sp < (int32_t)at_u32(cell))
        at_put32(cell, sp);
}

#ifdef __m68k__

void sis_stack_mark(uint32_t cell)
{
    uint32_t sp;

    __asm__ volatile("move.l %%sp,%0" : "=r"(sp));
    stack_mark_with(cell, sp);
}

/* $10110 (FUN_00010110) and $1010A (FUN_0001010a), the interrupt
 * bracket. Two instructions each, `move.w #imm,SR` and `rts`, six bytes
 * each, which is exactly the size of the entry patch.
 *
 * THESE WERE WRITTEN AS HELPERS AND WERE ALWAYS THE PORT. The bodies
 * below predate the substitution by months, spelled from the same two
 * ROM instructions, and $2BC5C reached them through sis_rom_10110 and
 * sis_rom_1010a while they sat here: a second pair under new names was
 * drafted before a grep found these, which is the duplicate the audit's
 * one-routine-one-port rule exists to stop. Tagging what was here is
 * the whole of the change.
 *
 * THEY WRITE THE WHOLE STATUS REGISTER AND NOT JUST THE MASK. $2700 and
 * $2000 both set S, clear T and clear all five condition codes; only
 * the mask differs, 7 against 0. A port reaching for the mask alone,
 * `ori.w #$0700,SR` or an and of $F8FF, would leave the caller's
 * condition codes standing and no enable-and-disable test would see it.
 * diff_1010a enters with every CCR bit set and requires the whole
 * register back. That is also why "cc" joined the clobber list here: it
 * was absent, and GCC was entitled to believe a flag set before the
 * call was still good after it.
 *
 * THERE IS NO C FOR THIS. The status register has no name in the
 * language and no builtin reaches it. "memory" is not decoration
 * either: admitting interrupts is a barrier, and without it GCC may
 * move a store from before the call to after it, where the handler it
 * just let in could read the old value.
 *
 * 1.41x EACH, 41 cycles against 29, and all twelve of the difference
 * are the harness: the entry JMP, the shim's jsr and its rts around a
 * single instruction. There is no body to be slower at.
 *
 * NO ab_sub ROW, AND THAT IS NOT AN OVERSIGHT. These are called 243
 * and 242 times in attract, so a row would pair plenty of calls, and it
 * would compare nothing: no arguments, no answer, not one read or write
 * to memory. The only effect either has is on a register ab_sub does
 * not look at. A row here would agree with a port that did nothing at
 * all, so the differential above is the whole gate by design.
 *
 * `noinline` IS HOLDING A LATENT FAULT SHUT AND IS NOT A STYLE CHOICE.
 * Without it GCC inlines both into sis_bank_select, which is faster,
 * 0.87x against 1.15x, and matches Atari's instruction order exactly:
 * $2BC5C unmasks at $2BCBE and restores D2 at $2BCC4, after. It also
 * makes diff_1a444 fault at frame 2, an address error on the `rte` in
 * sis_vblank_isr with the interrupt frame's saved PC ODD, one byte
 * below the instruction boundary it was taken at.
 *
 * THAT IS A TIMING TRIGGER AND THE FAULT IS SOMEBODY ELSE'S. Padding
 * the inlined body with three nops, which is what the two jsr/rts pairs
 * cost, makes it pass again; so do six and twelve. The semantics are
 * identical in every variant, so what the inline form does is land the
 * unmask on one particular cycle, and something in the VBLANK path
 * mishandles an interrupt taken there. Keeping the call shape is the
 * cheap half; the fault itself is project-sisyphus-mgd4, and this
 * attribute should come off once it is found. */
__attribute__((noinline)) void sis_irq_mask(void)
{
    __asm__ volatile("move.w #0x2700,%%sr" : : : "cc", "memory");
}

__attribute__((noinline)) void sis_irq_unmask(void)
{
    __asm__ volatile("move.w #0x2000,%%sr" : : : "cc", "memory");
}

void sis_halt(void)
{
    sis_irq_mask();
    /* $28A8E branches to itself. Nothing pets the watchdog from
     * here, which is the point: the board resets into self test. */
    for (;;) {
    }
}

/* $2822E, tagged for tools/audit.py (FUN_0002822e).
 *
 * THE DEADMAN'S HANG, and that is the whole routine: `addq.b #1,D0` and
 * a branch to itself. It never returns and it never pets the watchdog,
 * which is the point - the board resets. Both callers are ported, so
 * both reach this C: the pace service when sis_heartbeat[0] has stood
 * still for more than twenty frames, and the spawn service when a
 * slot's clock passes 400.
 *
 * NO SHIM AND NO ENTRY PATCH, which is not a limitation. $2822E is four
 * bytes where an entry JMP is six, so substitute.py could not patch it
 * even if it needed to - and it does not need to. Both callers are
 * substituted, so Atari's own `jsr`s at $25212 and $2885A never execute
 * and those four bytes are unreachable in the patched image. A shim
 * would only put an unpatchable address into redirects.txt.
 *
 * IT DOES NOT MASK FIRST, unlike sis_halt above: it is reached from
 * inside the VBLANK handler, where the level already is.
 *
 * `for (;;)` IS A GUARANTEE AND NOT A HOPE. C carves an infinite loop
 * with a CONSTANT controlling expression out of the forward-progress
 * rule - C11 6.8.5p6 only lets an implementation assume termination
 * when the expression is NOT constant - so GCC must emit the branch.
 * That is C and not C++, where the same loop is undefined.
 *
 * DROPPING THE `addq.b` IS UNOBSERVABLE. Nothing reads D0 again,
 * because nothing returns, so the two bytes buy nothing. */
void sis_deadman(void)
{
    for (;;) {
    }
}

#else

unsigned int sis_irq_mask_count;
unsigned int sis_irq_unmask_count;
unsigned int sis_halt_count;
unsigned int sis_deadman_count;
unsigned int sis_watchdog_pets;
uint32_t sis_stack_value;
void (*sis_watchdog_hook)(void);

void sis_irq_mask(void)
{
    sis_irq_mask_count++;
}

void sis_irq_unmask(void)
{
    sis_irq_unmask_count++;
}

void sis_halt(void)
{
    /* Counts and returns. Every caller returns immediately after,
     * and the ROM runs nothing after its own spin, so a test sees
     * the same thing either way. */
    sis_halt_count++;
}

void sis_deadman(void)
{
    sis_deadman_count++;
}

void sis_stack_mark(uint32_t cell)
{
    stack_mark_with(cell, sis_stack_value);
}

#endif

/* $2BC5C (FUN_0002bc5c): the slapstic bank select, one flag word in and
 * the selected bank's first word out.
 *
 * THE READS ARE THE ROUTINE. The PAL gating $080000-$087FFF has no data
 * pins, so each access is a command and the value is noise; three of
 * the five here have their result discarded outright. at_rd16_io is a
 * volatile access for exactly that reason, and SIS_NATIVE_MEMBUS makes
 * it ONE move.w rather than the portable form's two byte reads, which
 * would be two different commands at two different addresses.
 *
 * A READ-WATCH IS WHAT PINS THEM, and nothing else here does. Bits 0, 1
 * and 7 each add a read whose whole effect is inside the PAL, so none of
 * the obvious checks sees it: the window's CONTENTS read back as $FFFF,
 * which is also what ab_sub's `inputs` compares, and phosphor emulates
 * the chip without exposing its trace to a script. What does work is
 * m.watch(addr, "read"), which reports each access with its address:
 * diff_2bc5c's J5 compares the whole sequence against ten transcribed
 * flag words on both legs, and deleting any one read fails it.
 *
 * diff_2bc5c carries the rest - $2FF40's argument, the bit that decides
 * whether it is called, D2 surviving, the interrupt level on return -
 * and the A/B row adds the answer over attract's own calls, which is
 * why the answer is a long. See below.
 *
 * A LONG AND NOT A WORD, which looks like the wrong type for a
 * `move.w (A0),D0` and is not. The ROM loads a mask with `moveq #$60,D0`
 * two instructions earlier, so D0's high half is zero when the word
 * lands in it and the routine leaves a defined 32-bit value behind. A
 * uint16_t port leaves the high half as whatever D0 held, which differs
 * from Atari's zero and is what ab_sub compares: the row's `answer`
 * reads the whole register. Nothing in the game looks at either - $1AD54
 * hands D0 on and its one caller at $1A53A never reads it - so this
 * costs one `moveq` to buy the strongest check the routine can have,
 * its answer over attract's own calls.
 *
 * THE TWO SR WRITES ARE CALLS, not sis_irq_mask and sis_irq_unmask,
 * which hold those same two instructions. romcall.h has the reason and
 * the measurement: inlining them is 0.87x where calling them is 1.15x,
 * and it hides two edges the frontier check exists to find. The ROM's
 * own call graph is worth 0.28x here.
 *
 * IT RETURNS UNMASKED WHATEVER IT WAS CALLED AT. The tail is $1010A, a
 * plain `move.w #$2000,sr`, so a caller at level 7 gets level 0 back.
 * That is the opposite of what the neighboring $2FFB8 does and is easy
 * to port the other way round, so diff_2bc5c enters masked and checks
 * for an unmasked return. */
uint32_t sis_bank_select(int16_t flags)
{
    uint32_t bank;

    sis_irq_mask();
    at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    if ((flags & 0x01) != 0) {
        at_rd16_io(SIS_SLAP_ALT_ADDR);
    }
    if ((flags & 0x02) != 0) {
        at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    }
    if ((flags & 0x10) != 0) {
        sis_bank_write_at((int32_t)(int16_t)((flags & 0x0C) >> 2));
    }
    if ((flags & 0x80) != 0) {
        at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    }
    bank = at_u16(SIS_SLAP_TABLE_ADDR + (uint32_t)(flags & 0x60));
    sis_irq_unmask();
    return bank;
}

