/* Machine control: one implementation for the cartridge, one for
 * the host. See sysctl.h for why these four are not ordinary C. */
#include "sysctl.h"

#include "membus.h"
#include "memmap.h"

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
