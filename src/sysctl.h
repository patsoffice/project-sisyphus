/* Sisyphus machine control: the things C cannot say.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Three ROM routines do something no portable C expression can:
 * they write the status register, or they deliberately stop.
 * Everywhere else this port models the ROM in C and lets a host
 * fixture place the addresses; here the operation itself is the
 * machine, so it lives behind these four calls and sysctl.c has
 * one implementation for the cartridge and one for the host.
 *
 * The host side is not a stub. Each call counts, so a host vector
 * can assert that a routine masked before it spun and unmasked
 * after - an ordering the board differential cannot see, since
 * neither the status register nor a watchdog kick leaves anything
 * in RAM to read back.
 */
#ifndef SISYPHUS_SYSCTL_H
#define SISYPHUS_SYSCTL_H

#include <stdint.h>

/* $2BC5C: the slapstic bank select. The flag word picks which of the
 * window's command addresses get read and which bank ends up gated in;
 * the answer is that bank's first word. See the port in sysctl.c for
 * why the reads cannot be written as plain C. */
uint32_t sis_bank_select(int16_t flags);

/* $10110: move.w #$2700,sr - mask every interrupt level. */
void sis_irq_mask(void);

/* $1010A: move.w #$2000,sr - back to level 0, supervisor. */
void sis_irq_unmask(void);

/* $28A88: mask, then spin forever WITHOUT petting the watchdog.
 *
 * This is not a crash and not a fault handler. The freeze loop
 * twenty lines above it in $28972 pets the watchdog every pass;
 * this one deliberately does not, so the board resets and the BIOS
 * comes up in its self test. That is how the service switch is
 * meant to work.
 *
 * On the cartridge it never returns. On the host it counts and
 * returns, which is observationally the same for anything a test
 * can see: the ROM runs nothing after it either, and every caller
 * returns immediately afterwards. */
void sis_halt(void);

/* $2822E: spin forever, interrupts left as they are.
 *
 * Two instructions, "addq.b #1,d0" and a branch to itself. Like
 * sis_halt this is a deliberate reset rather than a fault: $28788
 * jumps here when the heartbeat byte has stood still for more than
 * twenty frames, and with nothing petting the watchdog the board
 * reboots. The difference from sis_halt is only that it does not
 * mask first - it is already inside the VBLANK handler.
 *
 * Counts and returns on the host, for the same reason sis_halt
 * does. */
void sis_deadman(void);

/* $10132: keep the lowest stack pointer ever seen in `cell`.
 *
 * C cannot read the stack pointer, so the comparison lives here.
 * The ROM's test is "cmpa.l cell,sp" with a BPL, which is SIGNED
 * and takes the branch on zero - so the store happens only when
 * the pointer is strictly below what is recorded, and an equal
 * value is left as it stands.
 *
 * On the host the pointer comes from sis_stack_value, so a vector
 * can drive both directions and the boundary. */
void sis_stack_mark(uint32_t cell);

/* Any write to the watchdog clears it. THE ADDRESS IS NOT A PARAMETER:
 * $880000 is board-fixed, the map names it SIS_WATCHDOG_ADDR, and a
 * host fixture watches the cell by reading that name rather than by
 * being handed it. */
void sis_watchdog_pet(void);

#ifndef __m68k__
/* Host-only observation points. The counters let a vector assert
 * the mask/unmask ordering around a spin; the hook lets one drive
 * a loop that waits on hardware, by changing the input the loop
 * reads each time the watchdog is kicked. Without it a test that
 * entered $28972's freeze path would never leave it. */
extern unsigned int sis_irq_mask_count;
extern unsigned int sis_irq_unmask_count;
extern unsigned int sis_halt_count;
extern unsigned int sis_deadman_count;
extern unsigned int sis_watchdog_pets;
extern uint32_t sis_stack_value;
extern void (*sis_watchdog_hook)(void);
#endif

#endif /* SISYPHUS_SYSCTL_H */
