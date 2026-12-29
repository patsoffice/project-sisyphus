/* $1ACE0, the cartridge's ROM self-test.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SIS_SELFTEST_H
#define SIS_SELFTEST_H

/* $1ACE0: sum four banks of the Slapstic window into one byte and
 * answer 1 when it comes out $FB, 0 otherwise. The BIOS calls it
 * through src/crt0.S's .selftest_hook and reads the answer from D0;
 * see the definition for the ranges and the gap between them. */
int sis_board_selftest(void);

#endif /* SIS_SELFTEST_H */
