/* Machine control: one implementation for the cartridge, one for
 * the host. See sysctl.h for why these four are not ordinary C. */
#include "sysctl.h"

#include "membus.h"
#include "memmap.h"
#include "romcall.h"  /* sis_rom_2ff40, $2BC5C's one callee */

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

void sis_irq_mask(void)
{
    __asm__ volatile("move.w #0x2700,%%sr" : : : "memory");
}

void sis_irq_unmask(void)
{
    __asm__ volatile("move.w #0x2000,%%sr" : : : "memory");
}

void sis_halt(void)
{
    sis_irq_mask();
    /* $28A8E branches to itself. Nothing pets the watchdog from
     * here, which is the point: the board resets into self test. */
    for (;;) {
    }
}

void sis_deadman(void)
{
    /* $2822E, which does NOT mask first - it is reached from
     * inside the VBLANK handler, where the level already is. */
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

    sis_rom_10110();
    at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    if ((flags & 0x01) != 0) {
        at_rd16_io(SIS_SLAP_ALT_ADDR);
    }
    if ((flags & 0x02) != 0) {
        at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    }
    if ((flags & 0x10) != 0) {
        sis_rom_2ff40((int16_t)((flags & 0x0C) >> 2));
    }
    if ((flags & 0x80) != 0) {
        at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    }
    bank = at_u16(SIS_SLAP_TABLE_ADDR + (uint32_t)(flags & 0x60));
    sis_rom_1010a();
    return bank;
}
