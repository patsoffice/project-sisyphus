/* Machine control: one implementation for the cartridge, one for
 * the host. See sysctl.h for why these four are not ordinary C. */
#include "sysctl.h"

#include "membus.h"

/* NO `mem`. $28A24 is `clr.w $880000` - an absolute write to a
 * hardware cell - so the image base was never the routine's to take. */
void sis_watchdog_pet(uint32_t addr)
{
#ifndef __m68k__
    sis_watchdog_pets++;
    if (sis_watchdog_hook != 0) {
        sis_watchdog_hook(addr);
        return;
    }
#endif
    /* Any write clears it; the value does not matter. */
    at_put16(addr, 0);
}

/* The shared half: given a pointer value, keep it when it is
 * below what the cell holds. $10138 is a BPL, so equal does not
 * store. */
static void stack_mark_with(uint8_t *mem, uint32_t cell, uint32_t sp)
{
    if ((int32_t)sp < (int32_t)rd_l(mem, cell))
        wr_l(mem, cell, sp);
}

#ifdef __m68k__

void sis_stack_mark(uint8_t *mem, uint32_t cell)
{
    uint32_t sp;

    __asm__ volatile("move.l %%sp,%0" : "=r"(sp));
    stack_mark_with(mem, cell, sp);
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
void (*sis_watchdog_hook)(uint32_t addr);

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

void sis_stack_mark(uint8_t *mem, uint32_t cell)
{
    stack_mark_with(mem, cell, sis_stack_value);
}

#endif
