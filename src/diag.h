/* The operator menu's diagnostic screens.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SIS_DIAG_H
#define SIS_DIAG_H

/* $1A286: paint the color palette test and hold until PLAYER 1 START.
 * Reached from the BIOS through cartridge jump-table slot $1003C,
 * which the BIOS calls only after checking a JMP opcode is there. */
void sis_paltest_screen(void);

/* $19FF4: paint the motion object obscuring test and steer two
 * sprites over five fixed bars until PLAYER 1 START. Reached from the
 * BIOS through cartridge jump-table slot $10036. */
void sis_obscure_screen(void);

/* $28468: fold the controls into the two borrowed accumulators and
 * answer a flag word with a bit cleared per thing that happened. The
 * BIOS inverts and masks that answer into sis_yscroll, where
 * sis_obscure_screen reads it as four direction bits. */
int32_t sis_diag_input(void);

#endif /* SIS_DIAG_H */
